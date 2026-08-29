#include "app.h"
#include "config.h"

int main(int argc, char* argv[])
{
	for (int i = 1; i < argc; ++i)
	{
		config::assetPaths.push_back(argv[i]);
	}

	App app{};
	app.Init();
	app.Run();
}