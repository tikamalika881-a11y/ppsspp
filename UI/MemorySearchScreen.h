#pragma once

#include <string>
#include <vector>

#include "Core/CwCheat.h"
#include "UI/BaseScreens.h"

class MemorySearchScreen : public UIBaseScreen {
public:
	MemorySearchScreen();
	~MemorySearchScreen() override;

	const char *tag() const override { return "MemorySearch"; }
	bool key(const KeyInput &key) override;

protected:
	void CreateViews() override;

private:
	void RunFirstScan();
	void RunUnknownScan();
	void RunNextScan();
	void ResetSearch();
	bool ParseValue(u32 *value) const;
	bool ParseValueForType(std::string_view input, MemorySearch::ValueType type, u32 *value) const;
	std::string TypeLabel() const;
	std::string FilterLabel() const;

	static constexpr size_t ROWS_PER_PAGE = 40;
	MemorySearch::ValueType valueType_ = MemorySearch::ValueType::U32;
	MemorySearch::Filter filter_ = MemorySearch::Filter::Changed;
	std::string valueText_;
	std::string statusText_ = "Masukkan nilai, lalu mulai pencarian.";
	std::vector<MemorySearch::Result> results_;
	std::vector<MemorySearch::SavedResult> savedResults_;
	int inputDialogToken_ = -1;
	size_t resultPage_ = 0;
	size_t savedPage_ = 0;
	bool initialized_ = false;
};
