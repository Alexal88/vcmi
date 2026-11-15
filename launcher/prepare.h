/*
 * prepare.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

namespace launcher
{
#ifdef VCMI_IOS
class PreparedStartup
{
	PreparedStartup() = default;
	friend PreparedStartup prepareStartup();
};

/// Runs non-UI launcher initialization. On iOS this must have a single owner
/// and complete before any MainWindow is constructed.
PreparedStartup prepareStartup();
#endif

void prepare();
}
