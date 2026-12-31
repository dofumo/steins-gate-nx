-- the small wheel, hourglass and gear, bottom right
root.LoadingDisplay = {
    ResourceLoadBgAnim = "LoadingNothing",
    SaveLoadBgAnim = "LoadingNothing",
    LoadingIconAnim = "LoadingDisc",
    LoadingTextAnim = "LoadingNothing",
    ResourceBgPos = { X = 0, Y = 0 },
    SaveBgPos = { X = 0, Y = 0 },
    IconPos = { X = 1830, Y = 990 },
    TextPos = { X = 0, Y = 0 },
    FadeInDuration = 0.66,
    FadeOutDuration = 0.33
};

MakeAnimation({ Name = "LoadingDisc", Sheet = "Data", FirstFrameX = 0, FirstFrameY = 143, FrameWidth = 53, ColWidth = 53,
                FrameHeight = 52, RowHeight = 52, Frames = 3, Duration = 0.8, Rows = 3, Columns = 1,
                PrimaryDirection = AnimationDirections.Down });
MakeAnimation({ Name = "LoadingNothing", Sheet = "Data", FirstFrameX = 3040, FirstFrameY = 1700, FrameWidth = 8, ColWidth = 8,
                FrameHeight = 8, RowHeight = 8, Frames = 1, Duration = 1, Rows = 1, Columns = 1,
                PrimaryDirection = AnimationDirections.Down });
