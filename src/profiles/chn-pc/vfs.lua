-- Steam release (App 1961950): CRI CPK archives under Data/. ChnPcGameDir is
-- set by the including profile, because the host links the game folder under
-- the id of the launched profile.
local dataDir = ChnPcGameDir .. "/Data";

root.Vfs = {
    Mounts = {
        ["script"] = {dataDir .. "/script.cpk"},
        ["system"] = {dataDir .. "/system.cpk"},
        ["bgm"] = {dataDir .. "/bgm.cpk"},
        ["se"] = {dataDir .. "/se.cpk"},
        ["sysse"] = {dataDir .. "/sysse.cpk"},
        ["voice"] = {dataDir .. "/voice.cpk"},
        ["bg"] = {dataDir .. "/bg.cpk"},
        ["chara"] = {dataDir .. "/chara.cpk"},
        ["mask"] = {dataDir .. "/mask.cpk"},
        ["movie"] = {dataDir .. "/movie.cpk"},
        ["mes"] = {dataDir .. "/mes00.cpk"}
    }
};
