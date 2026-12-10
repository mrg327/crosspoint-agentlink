// agentui_preview: draws every scene into a RecordCanvas and writes <dir>/<scene>.json (the calls,
// glyph masks included). lib/AgentUi/tools/preview.py paints them as PNG pictures.
//   build/aui/agentui_preview [dir]     (dir defaults to "preview" beside the binary's cwd)
#include <sys/stat.h>

#include <cstdio>
#include <string>
#include <vector>

#include "Scenes.h"

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : "preview";
  mkdir(dir.c_str(), 0755);
  std::vector<scenes::Scene> list = scenes::all();
  for (const scenes::Scene& sheet : scenes::sheets()) list.push_back(sheet);
  for (const scenes::Scene& scene : list) {
    RecordCanvas canvas;
    scenes::draw(scene, canvas);
    const std::string path = dir + "/" + scene.name + ".json";
    FILE* f = fopen(path.c_str(), "w");
    if (!f) {
      fprintf(stderr, "cannot write %s\n", path.c_str());
      return 1;
    }
    canvas.writeJson(f, scenes::SCREEN_W, scene.height);
    fclose(f);
    printf("%s (%zu calls)\n", path.c_str(), canvas.ops().size());
  }
  return 0;
}
