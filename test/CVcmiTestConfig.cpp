/*
 * CVcmiTestConfig.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "CVcmiTestConfig.h"

#include "../lib/GameLibrary.h"
#include "../lib/filesystem/Filesystem.h"
#include "../lib/filesystem/CFilesystemLoader.h"

boost::filesystem::path CVcmiTestConfig::testDataDirectory;

const boost::filesystem::path & CVcmiTestConfig::dataDirectory()
{
	assert(!testDataDirectory.empty());
	return testDataDirectory;
}

void CVcmiTestConfig::SetUp()
{
	testDataDirectory = boost::filesystem::temp_directory_path() / boost::filesystem::unique_path("vcmi-tests-%%%%-%%%%-%%%%-%%%%");
	ASSERT_TRUE(boost::filesystem::create_directory(testDataDirectory));
	ownsDataDirectory = true;
	boost::filesystem::create_directories(testDataDirectory / "config");
	boost::filesystem::create_directories(testDataDirectory / "Saves");
	CResourceHandler::initialize();
	CResourceHandler::removeFilesystem("root", "config");
	CResourceHandler::addFilesystem("root", "config", std::make_unique<CFilesystemLoader>("CONFIG/", testDataDirectory / "config"));
	CResourceHandler::removeFilesystem("local", "saves");
	CResourceHandler::addFilesystem("local", "saves", std::make_unique<CFilesystemLoader>("SAVES/", testDataDirectory / "Saves"));

	// useTestPreset activates the core+vcmi+vcmi-test preset (config/testModSettings.json),
	// so tests are independent of the developer's active mods and never overwrite the real
	// modSettings.json. The vcmi-test mod supplies all fixtures and flips on the HOTA map
	// format needed by TinyH3MBuilder.
	initializeBaseFilesystem(false, /*useTestPreset*/ true);
	auto library = std::make_unique<GameLibrary>();
	library->initializeFilesystem(/*useTestPreset*/ true);
	library->initializeLibrary();
	setGameLibrary(std::move(library));
}

void CVcmiTestConfig::TearDown()
{
	setGameLibrary(nullptr);
	CResourceHandler::destroy();
	if(ownsDataDirectory)
		boost::filesystem::remove_all(testDataDirectory);
	testDataDirectory.clear();
}

