#include <Application.h>
#include <Path.h>
#include <Roster.h>
#include <FindDirectory.h>

#include <unistd.h>

#include "MainWindow.h"
#include "Views.h"

static const char* kSignature = "application/x-vnd.RWorldSDR";

// data/receivers.json: next to the executable, one level up, or the
// non-packaged data folder
static std::string
FindData()
{
	std::vector<std::string> dirs;
	app_info info;
	if (be_app->GetAppInfo(&info) == B_OK) {
		BPath p(&info.ref);
		p.GetParent(&p);
		dirs.push_back(std::string(p.Path()) + "/data");
		p.GetParent(&p);
		dirs.push_back(std::string(p.Path()) + "/data");
	}
	BPath u;
	if (find_directory(B_USER_NONPACKAGED_DATA_DIRECTORY, &u) == B_OK)
		dirs.push_back(std::string(u.Path()) + "/RWorldSDR");
	if (find_directory(B_SYSTEM_DATA_DIRECTORY, &u) == B_OK)
		dirs.push_back(std::string(u.Path()) + "/RWorldSDR");
	dirs.push_back("data");
	for (size_t i = 0; i < dirs.size(); i++) {
		std::string f = dirs[i] + "/receivers.json";
		if (access(f.c_str(), R_OK) == 0)
			return f;
	}
	return dirs[0] + "/receivers.json";
}

class App : public BApplication {
public:
	App() : BApplication(kSignature) {}
	void ReadyToRun()
	{
		std::vector<Receiver> receivers;
		std::string error;
		std::string data = FindData();
		LoadReceivers(data, receivers, error);
		Theme::InitScale();
		Theme::LoadFlags(data.substr(0, data.rfind('/') + 1));
		(new MainWindow(receivers, error))->Show();
	}
};

int
main()
{
	App app;
	app.Run();
	return 0;
}
