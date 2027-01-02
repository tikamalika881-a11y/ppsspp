#pragma once

#include <string>
#include <vector>

#include "Core/CwCheat.h"
#include "UI/BaseScreens.h"

class MemorySearchScreen : public UIBaseScreen {
public:
	const char *tag() const override { return "MemorySearch"; }

protected:
	void CreateViews() override;

private:
	void RunFirstScan();
	void RunNextScan();
	void ResetSearch();
	bool ParseValue(u32 *value) const;
	std::string TypeLabel() const;
	std::string FilterLabel() const;

	MemorySearch::ValueType valueType_ = MemorySearch::ValueType::U32;
	MemorySearch::Filter filter_ = MemorySearch::Filter::Changed;
	std::string valueText_;
	std::string statusText_ = "Masukkan nilai desimal atau hex, lalu pilih Pencarian pertama.";
	std::vector<MemorySearch::Result> results_;
	std::vector<MemorySearch::SavedResult> savedResults_;
	bool initialized_ = false;
};
