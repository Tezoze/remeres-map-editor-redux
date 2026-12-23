#ifndef RME_TESTS_SUPPORT_DIALOG_ANSWERS_H_
#define RME_TESTS_SUPPORT_DIALOG_ANSWERS_H_

#include <wx/app.h>
#include <wx/modalhook.h>
#include <wx/msgdlg.h>

#include <string>
#include <vector>

/// Answers every dialog without showing it.
class DialogAnswers : public wxModalDialogHook {
public:
	explicit DialogAnswers(int answer) : answer(answer) {
		// DialogUtil asks the application for its main window.
		if (!wxTheApp) {
			wxApp::SetInstance(new wxApp);
		}
		Register();
	}
	~DialogAnswers() override {
		Unregister();
	}

	std::vector<std::string> messages;

protected:
	int Enter(wxDialog* dialog) override {
		const auto* box = dynamic_cast<const wxMessageDialog*>(dialog);
		messages.push_back(box ? box->GetMessage().utf8_string() : "not a message box");
		return answer;
	}

private:
	int answer;
};

#endif // RME_TESTS_SUPPORT_DIALOG_ANSWERS_H_
