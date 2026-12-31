-- CHAOS;HEAD NOAH, Steam, with the Simplified Chinese LanguageBarrier patch
-- ("CHAOS;HEAD NOAH Overhaul Chinese Simplified Patch (Steam)", checked with
-- patchVersion 1.0.2). The patch hooks the Windows executable; the equivalent
-- is set up here from the patch's own patchdef.json, so none of its data is
-- copied into the profile.
ChnPcId = "chn-pc-zhs";
ChnPcGameDir = root.BasePaths.RootGamedataDir .. "/chn-pc-zhs";
include(root.BasePaths.RootProfilesDir .. "/chn-pc/common.lua");
include(root.BasePaths.RootProfilesDir .. "/chn-pc/json.lua");
include(root.BasePaths.RootProfilesDir .. "/chn-pc-zhs/languagebarrier.lua");
