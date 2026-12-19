#include <cstdlib>
#include <ctime>
#include "core/Engine.h"

// 程式進入點：建立 Engine，剩下的都交給 Engine 和各個 Scene
int main(int argc, char** argv) {
    srand((unsigned)time(nullptr));

    Engine engine;
    if (!engine.init(argc, argv)) return 1;
    engine.run();
    return 0;
}
