-- QUICK SAVED, bottom left, with a light that runs over it
root.SaveIcon = {
    ForegroundAnimation = "SaveIcon",
    DefaultPosition = { X = 64, Y = 978 },
    BackgroundSprite = "SaveIconBg",
    BackgroundOffset = { X = 0, Y = 0 },
    BackgroundMaxAlpha = 0.0,
    FadeInDuration = 0.5,
    FadeOutDuration = 0.25
};

MakeAnimation({ Name = "SaveIcon", Sheet = "Data", FirstFrameX = 74, FirstFrameY = 145, FrameWidth = 183, ColWidth = 183,
                FrameHeight = 83, RowHeight = 87, Frames = 4, Duration = 0.4, Rows = 4, Columns = 1,
                PrimaryDirection = AnimationDirections.Down });

root.Sprites["SaveIconBg"] = { Sheet = "Data", Bounds = { X = 3040, Y = 1700, Width = 8, Height = 8 } };
