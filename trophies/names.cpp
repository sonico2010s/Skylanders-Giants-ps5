// The game's achievements (RecompTrophy's reader) as a C table: trophy, grade, name.
#include <cstdio>
#include "game.h"
int main(int, char** argv) {
  game::Info info; std::string error;
  if (!game::Read(argv[1], info, error, nullptr)) return 1;
  for (auto& a : info.achievements) {
    std::printf("\"%u %u %d ", a.id, a.id, a.gamerscore <= 10 ? 4 : a.gamerscore <= 25 ? 3 : 2);
    for (char c : a.name[0]) { if (c == '"' || c == '\\') std::putchar('\\'); std::putchar(c); }
    std::printf("\\n\"\n");
  }
}
