#pragma once

// the split screen: one effect on in the left part of the picture, off in the right (the frame is drawn
// twice); for seeing what an effect does, and for the screenshots of the documentation
struct CompareItem {
    const char* name;
    bool* flag;
};
extern const CompareItem COMPARE_ITEMS[];
extern const int COMPARE_ITEM_COUNT;
extern bool compareActive;
extern int compareItem;
extern float compareSplit;   // 0..1: where the line is, from the left

void renderCompared();   // in place of renderFrame()
void drawCompareOverlay();   // the line and the labels (ImGui, after the scene)
