#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string_view>

#include "Common/UI/ScrollView.h"
#include "Common/UI/View.h"
#include "Common/UI/ViewGroup.h"
#include "UI/MemorySearchScreen.h"

std::string MemorySearchScreen::TypeLabel() const {
	switch (valueType_) {
	case MemorySearch::ValueType::U8:
		return "Ukuran nilai: 8-bit";
	case MemorySearch::ValueType::U16:
		return "Ukuran nilai: 16-bit";
	case MemorySearch::ValueType::U32:
	default:
		return "Ukuran nilai: 32-bit";
	}
}

std::string MemorySearchScreen::FilterLabel() const {
	switch (filter_) {
	case MemorySearch::Filter::Exact:
		return "Filter berikutnya: Nilai tepat";
	case MemorySearch::Filter::GreaterThan:
		return "Filter berikutnya: Lebih besar dari";
	case MemorySearch::Filter::LessThan:
		return "Filter berikutnya: Lebih kecil dari";
	case MemorySearch::Filter::Changed:
		return "Filter berikutnya: Berubah";
	case MemorySearch::Filter::Unchanged:
		return "Filter berikutnya: Tidak berubah";
	case MemorySearch::Filter::Increased:
		return "Filter berikutnya: Meningkat";
	case MemorySearch::Filter::Decreased:
		return "Filter berikutnya: Menurun";
	}
	return "Filter berikutnya";
}

bool MemorySearchScreen::ParseValue(u32 *value) const {
	std::string_view input(valueText_);
	while (!input.empty() && (input.front() == ' ' || input.front() == '\t')) {
		input.remove_prefix(1);
	}
	while (!input.empty() && (input.back() == ' ' || input.back() == '\t')) {
		input.remove_suffix(1);
	}
	if (input.empty()) {
		return false;
	}

	int base = 10;
	if (input.size() > 2 && input[0] == '0' && (input[1] == 'x' || input[1] == 'X')) {
		base = 16;
		input.remove_prefix(2);
		if (input.empty()) {
			return false;
		}
	}

	uint64_t parsed = 0;
	const auto result = std::from_chars(input.data(), input.data() + input.size(), parsed, base);
	if (result.ec != std::errc{} || result.ptr != input.data() + input.size() || parsed > 0xFFFFFFFFULL) {
		return false;
	}

	const u32 maxValue = (u32)valueType_ == 1 ? 0xFF : ((u32)valueType_ == 2 ? 0xFFFF : 0xFFFFFFFF);
	if (parsed > maxValue) {
		return false;
	}
	*value = (u32)parsed;
	return true;
}

void MemorySearchScreen::RunFirstScan() {
	u32 value = 0;
	if (!ParseValue(&value)) {
		statusText_ = "Nilai tidak valid. Gunakan angka desimal atau format hex seperti 0x7B.";
		RecreateViews();
		return;
	}

	const MemorySearch::Summary summary = MemorySearch::FirstScan(valueType_, value);
	results_ = MemorySearch::GetResults();
	char status[192];
	std::snprintf(status, sizeof(status), "Pencarian selesai: %zu kecocokan. Menampilkan %zu hasil sampel.",
		summary.matches, summary.stored);
	statusText_ = status;
	RecreateViews();
}

void MemorySearchScreen::RunNextScan() {
	if (results_.empty()) {
		statusText_ = "Lakukan Pencarian pertama sebelum menyaring hasil.";
		RecreateViews();
		return;
	}

	u32 value = 0;
	const bool needsCompareValue = filter_ == MemorySearch::Filter::Exact ||
		filter_ == MemorySearch::Filter::GreaterThan || filter_ == MemorySearch::Filter::LessThan;
	if (needsCompareValue && !ParseValue(&value)) {
		statusText_ = "Masukkan nilai desimal atau hex yang valid untuk filter Nilai tepat.";
		RecreateViews();
		return;
	}

	const MemorySearch::Summary summary = MemorySearch::NextScan(filter_, value);
	results_ = MemorySearch::GetResults();
	char status[192];
	std::snprintf(status, sizeof(status), "Penyaringan selesai: %zu hasil tersisa.", summary.matches);
	statusText_ = status;
	RecreateViews();
}

void MemorySearchScreen::ResetSearch() {
	MemorySearch::Reset();
	results_.clear();
	filter_ = MemorySearch::Filter::Changed;
	savedResults_ = MemorySearch::GetSavedResults();
	statusText_ = "Pencarian aktif direset. Daftar alamat tersimpan tetap aman.";
	RecreateViews();
}

void MemorySearchScreen::CreateViews() {
	using namespace UI;

	if (!initialized_) {
		valueType_ = MemorySearch::GetValueType();
		results_ = MemorySearch::GetResults();
		savedResults_ = MemorySearch::LoadSavedResults();
		initialized_ = true;
	}

	auto *root = new LinearLayout(ORIENT_VERTICAL);
	root->SetSpacing(6.0f);
	root->SetPadding(Margins(12, 12, 12, 12));
	root_ = root;

	root->Add(new TextView("Pencarian Memori PSP", new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	root->Add(new TextView("Pencarian membaca RAM PSP yang sedang diemulasikan.", new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	root->Add(new TextView("Cari nilai persis atau mulai dari nilai belum diketahui, lalu saring dengan pembanding seperti GameGuardian.", new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	root->Add(new TextView("Freeze hanya memengaruhi memori PSP, bukan RAM Android.", new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	root->Add(new TextView("Freeze tidak tersedia saat RetroAchievements Hardcore aktif.", new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));

	auto *valueEdit = root->Add(new TextEdit(valueText_, "Nilai memori", "Desimal atau hex, contoh 123 / 0x7B",
		new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	valueEdit->SetMaxLen(10);
	valueEdit->OnTextChange.Add([this, valueEdit](EventParams &) {
		valueText_ = valueEdit->GetText();
	});

	auto *typeChoice = root->Add(new Choice(TypeLabel()));
	typeChoice->OnClick.Add([this](EventParams &) {
		switch (valueType_) {
		case MemorySearch::ValueType::U8:
			valueType_ = MemorySearch::ValueType::U16;
			break;
		case MemorySearch::ValueType::U16:
			valueType_ = MemorySearch::ValueType::U32;
			break;
		case MemorySearch::ValueType::U32:
		default:
			valueType_ = MemorySearch::ValueType::U8;
			break;
		}
		MemorySearch::SetValueType(valueType_);
		results_.clear();
		statusText_ = "Ukuran nilai berubah. Mulai Pencarian pertama lagi.";
		RecreateViews();
	});

	auto *firstScan = root->Add(new Choice("Cari nilai persis"));
	firstScan->OnClick.Add([this](EventParams &) {
		RunFirstScan();
	});

	auto *unknownScan = root->Add(new Choice("Pencarian pertama: nilai belum diketahui"));
	unknownScan->OnClick.Add([this](EventParams &) {
		const MemorySearch::Summary summary = MemorySearch::FirstScanUnknown(valueType_);
		results_ = MemorySearch::GetResults();
		char status[192];
		std::snprintf(status, sizeof(status), "Pencarian awal selesai: %zu lokasi. Menampilkan %zu hasil sampel.",
			summary.matches, summary.stored);
		statusText_ = status;
		RecreateViews();
	});

	auto *filterChoice = root->Add(new Choice(FilterLabel()));
	filterChoice->OnClick.Add([this](EventParams &) {
		const int next = ((int)filter_ + 1) % 7;
		filter_ = (MemorySearch::Filter)next;
		RecreateViews();
	});

	auto *nextScan = root->Add(new Choice("Saring hasil"));
	nextScan->OnClick.Add([this](EventParams &) {
		RunNextScan();
	});

	auto *reset = root->Add(new Choice("Reset pencarian aktif"));
	reset->OnClick.Add([this](EventParams &) {
		ResetSearch();
	});

	root->Add(new TextView(statusText_, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	root->Add(new ItemHeader("Hasil (nilai desimal dan hex)"));

	auto *scroll = root->Add(new ScrollView(ORIENT_VERTICAL,
		new LinearLayoutParams(FILL_PARENT, FILL_PARENT, 1.0f)));
	scroll->SetTag("MemorySearchResults");

	auto *list = new LinearLayoutList(ORIENT_VERTICAL,
		new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT));
	list->SetSpacing(2.0f);
	scroll->Add(list);

	if (results_.empty()) {
		list->Add(new TextView("Belum ada hasil. Cari nilai yang terlihat di dalam game.",
			new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	} else {
		for (size_t i = 0; i < results_.size(); ++i) {
		const u32 address = results_[i].address;
		const u32 value = results_[i].value;
		const int hexDigits = (int)valueType_ * 2;
		char label[128];
		std::snprintf(label, sizeof(label), "0x%08X  |  %u  (0x%0*X)",
			address, value, hexDigits, value);

		auto *row = list->Add(new LinearLayout(ORIENT_HORIZONTAL,
			new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
		row->SetSpacing(4.0f);
		auto *freeze = row->Add(new CheckBox(&results_[i].frozen, label));
		freeze->OnClick.Add([this, address, i](EventParams &) {
			if (i < results_.size() && !MemorySearch::SetFrozen(address, results_[i].frozen)) {
				results_[i].frozen = false;
				statusText_ = "Freeze tidak tersedia saat Hardcore aktif.";
				RecreateViews();
			}
		});
		auto *save = row->Add(new Choice("Simpan"));
		save->OnClick.Add([this, address](EventParams &) {
			if (MemorySearch::SaveResult(address)) {
				savedResults_ = MemorySearch::GetSavedResults();
				statusText_ = "Alamat berhasil disimpan ke daftar game ini.";
			} else {
				statusText_ = "Alamat tidak ditemukan di hasil pencarian.";
			}
			RecreateViews();
		});
	}
	}

	root->Add(new ItemHeader("Daftar tersimpan (otomatis disimpan di PSP/Cheats)"));
	if (savedResults_.empty()) {
		root->Add(new TextView("Belum ada alamat tersimpan. Tekan Simpan pada hasil pencarian.",
			new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	} else {
		auto *savedScroll = root->Add(new ScrollView(ORIENT_VERTICAL,
			new LinearLayoutParams(FILL_PARENT, FILL_PARENT, 1.0f)));
		auto *savedList = new LinearLayoutList(ORIENT_VERTICAL,
			new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT));
		savedList->SetSpacing(2.0f);
		savedScroll->Add(savedList);

		for (size_t i = 0; i < savedResults_.size(); ++i) {
			const u32 address = savedResults_[i].address;
			const u32 value = savedResults_[i].value;
			const MemorySearch::ValueType type = savedResults_[i].type;
			const int hexDigits = (int)type * 2;
			char label[160];
			std::snprintf(label, sizeof(label), "0x%08X  |  %u  (0x%0*X)  [%d-bit]",
				address, value, hexDigits, value, (int)type * 8);

			auto *row = savedList->Add(new LinearLayout(ORIENT_HORIZONTAL,
				new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
			row->SetSpacing(4.0f);
			auto *freeze = row->Add(new CheckBox(&savedResults_[i].frozen, label));
			freeze->OnClick.Add([this, address, type, i](EventParams &) {
				if (i >= savedResults_.size()) {
					return;
				}
				if (!MemorySearch::SetSavedFrozen(address, type, savedResults_[i].frozen)) {
					savedResults_[i].frozen = false;
					statusText_ = "Freeze tidak tersedia saat Hardcore aktif.";
					RecreateViews();
				}
			});
			auto *remove = row->Add(new Choice("Hapus"));
			remove->OnClick.Add([this, address, type](EventParams &) {
				MemorySearch::RemoveSavedResult(address, type);
				savedResults_ = MemorySearch::GetSavedResults();
				statusText_ = "Alamat dihapus dari daftar tersimpan.";
				RecreateViews();
			});
		}
	}
}
