#pragma once
#include <GfxRenderer.h>

#include <string>
#include <vector>

struct PreviewScreen {
  const char* name;
  void (*render)(GfxRenderer& renderer);
};
const std::vector<PreviewScreen>& previewScreens();
const PreviewScreen* findScreen(const std::string& name);
void mkdir_p(const std::string& path);
