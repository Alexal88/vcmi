/*
 * prepare.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "prepare.h"
#include "prepare_p.h"
#include "../vcmiqt/launcherdirs.h"
#include "helper.h"
#include "../lib/VCMIDirs.h"
#include "../lib/filesystem/Filesystem.h"
#include "../lib/logging/CBasicLogConfigurator.h"
#include <QDir>

namespace launcher
{
void prepare()
{
#ifdef VCMI_ANDROID
	prepareAndroid();
#elif defined(VCMI_IOS)
	prepareIos();
	return; // UIKit setup must stay on the main thread; bootstrap runs separately.
#endif
	CLauncherDirs::prepare();
}

#ifdef VCMI_IOS
PreparedStartup prepareStartup()
{
	QDir::setCurrent(QApplication::applicationDirPath());
	CBasicLogConfigurator logConfigurator(VCMIDirs::get().userLogsPath() / "VCMI_Launcher_log.txt", nullptr);
	logConfigurator.configureDefault();
	CLauncherDirs::prepare();
	CResourceHandler::initialize();
	CResourceHandler::load("config/filesystem.json");
	Helper::loadSettings();
	return PreparedStartup{};
}
#endif
}
