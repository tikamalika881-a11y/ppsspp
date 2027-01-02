#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string_view>

#include "Common/System/Request.h"
#include "Common/UI/ScrollView.h"
#include "Common/UI/View.h"
#include "Common/UI/ViewGroup.h"
#include "UI/MemorySearchScreen.h"

MemorySearchScreen::MemorySearchScreen()
	: inputDialogToken_(g_requestManager.GenerateRequesterToken()) {
}

MemorySearchScreen::~MemorySearchScreen() {
	// Prevent an outstanding Android input dialog from calling back into a destroyed screen.
	if (inputDialogToken_ >= 0) {
		g_requestManager.ForgetRequestsWithToken(inputDialogToken_);
	}
}

bool MemorySearchScreen::key(const KeyInput &key) {
	// UIScreen does not automatically close itself on Escape/Back. Handle it here
	// so Android's system Back button reliably returns to the game.
	if ((key.flags & KeyInputFlags::DOWN) && UI::IsEscapeKey(key)) {
		TriggerFinish(DR_BACK);
		return true;
	}
	return UIScreen::key(key);
}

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
		return "Filter: Nilai tepat";
	case MemorySearch::Filter::GreaterThan:
		return "Filter: Lebih besar dari";
	case MemorySearch::Filter::LessThan:
		return "Filter: Lebih kecil dari";
	case MemorySearch::Filter::Changed:
		return "Filter: Berubah";
	case MemorySearch::Filter::Unchanged:
		return "Filter: Tidak berubah";
	case MemorySearch::Filter::Increased:
		return "Filter: Meningkat";
	case MemorySearch::Filter::Decreased:
		return "Filter: Menurun";
	}
	return "Pilih filter";
}

bool MemorySearchScreen::ParseValue(u32 *value) const {
	return ParseValueForType(valueText_, valueType_, value);
}

bool MemorySearchScreen::ParseValueForType(std::string_view input, MemorySearch::ValueType type, u32 *value) const {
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

	const u32 maxValue = (u32)type == 1 ? 0xFF : ((u32)type == 2 ? 0xFFFF : 0xFFFFFFFF);
	if (parsed > maxValue) {
		return false;
	}
	*value = (u32)parsed;
	return true;
}
void MemorySearchScreen::RunFirstScan() {
	u32 value = 0;
	if (!ParseValue(&value)) {
		statusText_ = "Nilai tidak valid. Contoh: 123 atau 0x7B.";
		RecreateViews();
		return;
	}

	const MemorySearch::Summary summary = MemorySearch::FirstScan(valueType_, value);
	results_ = MemorySearch::GetResults();
	resultPage_ = 0;
	char status[160];
	std::snprintf(status, sizeof(status), "Ditemukan %zu kecocokan. Sampel disimpan: %zu.",
		summary.matches, summary.stored);
	statusText_ = status;
	RecreateViews();
}

void MemorySearchScreen::RunUnknownScan() {
	const MemorySearch::Summary summary = MemorySearch::FirstScanUnknown(valueType_);
	results_ = MemorySearch::GetResults();
	resultPage_ = 0;
	char status[160];
	std::snprintf(status, sizeof(status), "Pencarian awal: %zu lokasi. Sampel: %zu.",
		summary.matches, summary.stored);
	statusText_ = status;
	RecreateViews();
}

void MemorySearchScreen::RunNextScan() {
	if (results_.empty()) {
		statusText_ = "Mulai pencarian pertama sebelum menyaring.";
		RecreateViews();
		return;
	}

	u32 value = 0;
	const bool needsCompareValue = filter_ == MemorySearch::Filter::Exact ||
		filter_ == MemorySearch::Filter::GreaterThan || filter_ == MemorySearch::Filter::LessThan;
	if (needsCompareValue && !ParseValue(&value)) {
		statusText_ = "Masukkan nilai pembanding yang valid.";
		RecreateViews();
		return;
	}

	const MemorySearch::Summary summary = MemorySearch::NextScan(filter_, value);
	results_ = MemorySearch::GetResults();
	resultPage_ = 0;
	char status[160];
	std::snprintf(status, sizeof(status), "Penyaringan selesai. Hasil tersisa: %zu.", summary.matches);
	statusText_ = status;
	RecreateViews();
}

void MemorySearchScreen::ResetSearch() {
	MemorySearch::Reset();
	results_.clear();
	resultPage_ = 0;
	filter_ = MemorySearch::Filter::Changed;
	savedResults_ = MemorySearch::GetSavedResults();
	statusText_ = "Pencarian aktif direset. Daftar tersimpan tidak dihapus.";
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

	// A single outer ScrollView keeps the controls and both lists in one flow.
	// The previous two weighted inner ScrollViews overflowed and drew over each other.
	auto *pageScroll = new ScrollView(ORIENT_VERTICAL,
		new LinearLayoutParams(FILL_PARENT, FILL_PARENT));
	root_ = pageScroll;

	auto *page = new LinearLayout(ORIENT_VERTICAL,
		new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT));
	page->SetSpacing(5.0f);
	page->SetPadding(Margins(10, 10, 10, 10));
	pageScroll->Add(page);

	auto *toolbar = page->Add(new LinearLayout(ORIENT_HORIZONTAL,
		new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	toolbar->SetSpacing(8.0f);
	auto *back = toolbar->Add(new Choice("Kembali ke game"));
	back->OnClick.Handle<UIScreen>(this, &UIScreen::OnBack);
	page->Add(new ItemHeader("Pencarian Memori PSP"));

	auto *valueEdit = page->Add(new TextEdit(valueText_, "Nilai memori PSP",
		"Ketuk untuk memasukkan desimal / 0xHEX",
		new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	valueEdit->SetMaxLen(10);
	// TextEdit has no direct Android soft-keyboard integration. This routes taps
	// to PPSSPP's native Android input dialog, which raises the system keyboard.
	valueEdit->SetUseInputDialog(inputDialogToken_);
	valueEdit->OnTextChange.Add([this, valueEdit](EventParams &) {
		valueText_ = valueEdit->GetText();
	});

	auto *typeChoice = page->Add(new Choice(TypeLabel()));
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
		resultPage_ = 0;
		statusText_ = "Ukuran berubah. Mulai pencarian pertama lagi.";
		RecreateViews();
	});

	auto *firstScan = page->Add(new Choice("Cari nilai persis"));
	firstScan->OnClick.Add([this](EventParams &) {
		RunFirstScan();
	});

	auto *unknownScan = page->Add(new Choice("Pencarian awal: nilai belum diketahui"));
	unknownScan->OnClick.Add([this](EventParams &) {
		RunUnknownScan();
	});

	auto *filterChoice = page->Add(new Choice(FilterLabel()));
	filterChoice->OnClick.Add([this](EventParams &) {
		filter_ = (MemorySearch::Filter)(((int)filter_ + 1) % 7);
		RecreateViews();
	});

	auto *nextScan = page->Add(new Choice("Saring hasil"));
	nextScan->OnClick.Add([this](EventParams &) {
		RunNextScan();
	});

	auto *reset = page->Add(new Choice("Reset pencarian aktif"));
	reset->OnClick.Add([this](EventParams &) {
		ResetSearch();
	});

	page->Add(new TextView(statusText_, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));

	page->Add(new TextView("Setiap alamat memiliki aksi Ubah nilai, Simpan, dan Freeze.", new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	page->Add(new ItemHeader("Hasil pencarian"));
	if (results_.empty()) {
		page->Add(new TextView("Belum ada hasil. Mulai pencarian di atas.",
			new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	} else {
		const size_t pages = (results_.size() + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
		if (resultPage_ >= pages) {
			resultPage_ = pages - 1;
		}
		const size_t begin = resultPage_ * ROWS_PER_PAGE;
		const size_t end = std::min(results_.size(), begin + ROWS_PER_PAGE);
		char pageLabel[96];
		std::snprintf(pageLabel, sizeof(pageLabel), "Menampilkan %zu-%zu dari %zu (halaman %zu/%zu).",
			begin + 1, end, results_.size(), resultPage_ + 1, pages);
		page->Add(new TextView(pageLabel, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));

		for (size_t i = begin; i < end; ++i) {
			const u32 address = results_[i].address;
			const u32 value = results_[i].value;
			const int hexDigits = (int)valueType_ * 2;
			char label[128];
			std::snprintf(label, sizeof(label), "0x%08X | %u (0x%0*X)",
				address, value, hexDigits, value);

			page->Add(new TextView(label, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
			auto *row = page->Add(new LinearLayout(ORIENT_HORIZONTAL,
				new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
			row->SetSpacing(5.0f);

			auto *edit = row->Add(new Choice("Ubah nilai"));
			edit->OnClick.Add([this, address, value](EventParams &) {
				System_InputBoxGetString(inputDialogToken_, "Ubah nilai memori",
					std::to_string(value), false, [this, address](std::string_view input, int) {
						u32 newValue = 0;
						if (!ParseValueForType(input, valueType_, &newValue)) {
							statusText_ = "Nilai baru tidak valid untuk ukuran ini.";
						} else if (MemorySearch::SetResultValue(address, newValue)) {
							results_ = MemorySearch::GetResults();
							savedResults_ = MemorySearch::GetSavedResults();
							statusText_ = "Nilai RAM PSP berhasil diubah.";
						} else {
							statusText_ = "Gagal mengubah nilai. Pastikan game aktif dan Hardcore mati.";
						}
						RecreateViews();
					});
			});

			auto *save = row->Add(new Choice("Simpan"));
			save->OnClick.Add([this, address](EventParams &) {
				if (MemorySearch::SaveResult(address)) {
					savedResults_ = MemorySearch::GetSavedResults();
					statusText_ = "Alamat dan nilai berhasil disimpan.";
				} else {
					statusText_ = "Gagal menyimpan alamat ke Memory Stick.";
				}
				RecreateViews();
			});

			auto *freeze = row->Add(new CheckBox(&results_[i].frozen, "Freeze"));
			freeze->OnClick.Add([this, address, i](EventParams &) {
				if (i < results_.size() && !MemorySearch::SetFrozen(address, results_[i].frozen)) {
					results_[i].frozen = false;
					statusText_ = "Freeze tidak tersedia saat Hardcore aktif.";
					RecreateViews();
				}
			});
		}

		if (pages > 1) {
			auto *nav = page->Add(new LinearLayout(ORIENT_HORIZONTAL,
				new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
			nav->SetSpacing(6.0f);
			if (resultPage_ > 0) {
				auto *previous = nav->Add(new Choice("Hasil sebelumnya"));
				previous->OnClick.Add([this](EventParams &) {
					--resultPage_;
					RecreateViews();
				});
			}
			if (resultPage_ + 1 < pages) {
				auto *next = nav->Add(new Choice("Hasil berikutnya"));
				next->OnClick.Add([this](EventParams &) {
					++resultPage_;
					RecreateViews();
				});
			}
		}
	}

	page->Add(new ItemHeader("Daftar tersimpan"));
	if (savedResults_.empty()) {
		page->Add(new TextView("Belum ada alamat tersimpan. Tekan Simpan pada hasil.",
			new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
	} else {
		const size_t pages = (savedResults_.size() + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
		if (savedPage_ >= pages) {
			savedPage_ = pages - 1;
		}
		const size_t begin = savedPage_ * ROWS_PER_PAGE;
		const size_t end = std::min(savedResults_.size(), begin + ROWS_PER_PAGE);
		char pageLabel[96];
		std::snprintf(pageLabel, sizeof(pageLabel), "Alamat tersimpan: %zu (halaman %zu/%zu).",
			savedResults_.size(), savedPage_ + 1, pages);
		page->Add(new TextView(pageLabel, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));

		for (size_t i = begin; i < end; ++i) {
			const u32 address = savedResults_[i].address;
			const u32 value = savedResults_[i].value;
			const MemorySearch::ValueType type = savedResults_[i].type;
			const int hexDigits = (int)type * 2;
			char label[144];
			std::snprintf(label, sizeof(label), "0x%08X | %u (0x%0*X) [%d-bit]",
				address, value, hexDigits, value, (int)type * 8);

			page->Add(new TextView(label, new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
			auto *row = page->Add(new LinearLayout(ORIENT_HORIZONTAL,
				new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
			row->SetSpacing(5.0f);

			auto *edit = row->Add(new Choice("Ubah nilai"));
			edit->OnClick.Add([this, address, value, type](EventParams &) {
				System_InputBoxGetString(inputDialogToken_, "Ubah nilai tersimpan",
					std::to_string(value), false, [this, address, type](std::string_view input, int) {
						u32 newValue = 0;
						if (!ParseValueForType(input, type, &newValue)) {
							statusText_ = "Nilai baru tidak valid untuk ukuran alamat ini.";
						} else if (MemorySearch::SetSavedValue(address, type, newValue)) {
							savedResults_ = MemorySearch::GetSavedResults();
							results_ = MemorySearch::GetResults();
							statusText_ = "Nilai berhasil diubah dan daftar tersimpan diperbarui.";
						} else {
							statusText_ = "Gagal mengubah nilai tersimpan. Pastikan game aktif dan Hardcore mati.";
						}
						RecreateViews();
					});
			});

			auto *freeze = row->Add(new CheckBox(&savedResults_[i].frozen, "Freeze"));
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
				statusText_ = "Alamat dihapus dari daftar.";
				if (savedPage_ > 0 && savedPage_ * ROWS_PER_PAGE >= savedResults_.size()) {
					--savedPage_;
				}
				RecreateViews();
			});
		}

		if (pages > 1) {
			auto *nav = page->Add(new LinearLayout(ORIENT_HORIZONTAL,
				new LinearLayoutParams(FILL_PARENT, WRAP_CONTENT)));
			nav->SetSpacing(6.0f);
			if (savedPage_ > 0) {
				auto *previous = nav->Add(new Choice("Sebelumnya"));
				previous->OnClick.Add([this](EventParams &) {
					--savedPage_;
					RecreateViews();
				});
			}
			if (savedPage_ + 1 < pages) {
				auto *next = nav->Add(new Choice("Berikutnya"));
				next->OnClick.Add([this](EventParams &) {
					++savedPage_;
					RecreateViews();
				});
			}
		}
	}
}
