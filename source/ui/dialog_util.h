//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_DIALOG_UTIL_H_
#define RME_UI_DIALOG_UTIL_H_

#include <wx/wx.h>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/// Without an application (a test) a dialog goes to the log and counts as cancelled.
class DialogUtil {
public:
	static long PopupDialog(wxWindow* parent, wxString title, wxString text, long style, wxString configsavename = wxEmptyString, uint32_t configsavevalue = 0);
	static long PopupDialog(wxString title, wxString text, long style, wxString configsavename = wxEmptyString, uint32_t configsavevalue = 0);

	// Asks before something is lost. Cancel is the default; true when the user chose the other button.
	static bool ConfirmDialog(const wxString& title, const wxString& text, const wxString& confirm_label);

	// Lets the user pick one of `choices`. Nothing when cancelled.
	[[nodiscard]] static std::optional<size_t> ChoiceDialog(
		wxWindow* parent,
		const wxString& title,
		const wxString& text,
		const std::vector<std::string>& choices,
		size_t preselected
	);

	// Lets the user pick an existing folder. Nothing when cancelled.
	[[nodiscard]] static std::optional<wxString> FolderDialog(const wxString& title);

	static void ListDialog(wxWindow* parent, wxString title, const std::vector<std::string>& vec);
	static void ListDialog(const wxString& title, const std::vector<std::string>& vec) {
		ListDialog(nullptr, title, vec);
	}

	// Warnings produced while loading client data or a map. Shown in a ListDialog, or, when
	// Config::SHOW_LOAD_WARNINGS_DIALOG is off, appended to load-warnings.log next to the
	// executable (falling back to the writable local directory) so the load is not blocked.
	static void LoadWarningsDialog(wxWindow* parent, const wxString& title, const std::vector<std::string>& warnings);
	static void LoadWarningsDialog(const wxString& title, const std::vector<std::string>& warnings) {
		LoadWarningsDialog(nullptr, title, warnings);
	}

	static void ShowTextBox(wxWindow* parent, wxString title, wxString contents);
	static void ShowTextBox(const wxString& title, const wxString& contents) {
		ShowTextBox(nullptr, title, contents);
	}

	static void ShowRichToolTip(const wxString& title, const wxString& message, wxWindow* win, const wxRect* rect = nullptr, int icon = wxICON_INFORMATION);
};

#endif
