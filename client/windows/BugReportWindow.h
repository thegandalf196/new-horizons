/* New Horizons bug report form. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <boost/filesystem/path.hpp>
#include "CWindowObject.h"
#include "../bugreport/BugReportDraft.h"
#include "../bugreport/BugReportSanitizer.h"

class BugReportTextInput;
class CButton;
class CToggleButton;
class CLabel;
class CMultiLineLabel;
class CFilledTexture;

class BugReportWindow final : public CWindowObject
{
	bugReport::Draft draft;
	std::array<std::shared_ptr<BugReportTextInput>, 5> inputs;
	std::array<std::string, 5> suggestedText; // what the form filled in by itself
	std::vector<std::shared_ptr<CIntObject>> decorations;
	std::shared_ptr<CFilledTexture> texture;
	std::shared_ptr<CToggleButton> includeLog;
	std::shared_ptr<CButton> reviewButton;
	std::shared_ptr<CButton> addLogButton;
	std::shared_ptr<CButton> copyButton;
	std::shared_ptr<CButton> detailsButton;
	std::shared_ptr<CMultiLineLabel> status;
	boost::filesystem::path logSource;
	bugReport::PrivateTerms privateTerms;
	// What the report adds by itself and which local files would help; shown on request.
	std::string details;
	std::string reviewedLog;
	bool reviewed = false;
	std::string copiedBody;
	std::function<void()> afterClose;

	void reviewLog();
	void addLog();
	void copyReport();
	void readFields();
	void openGitHub();
	bool hasTypedText() const;
	void cancel();
	void dismiss();
public:
	BugReportWindow(bugReport::Draft draft, boost::filesystem::path logSource, bugReport::PrivateTerms privateTerms,
		std::string details, bool filesToAttach, std::function<void()> afterClose);
	// Empty session directory opens a manual report for the current client log.
	static void openSession(const std::string & sessionDirectory, std::function<void()> onClose = nullptr);
	void showAll(Canvas & to) override;
};
