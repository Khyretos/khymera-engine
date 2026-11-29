#include "khy/InputKeys.h"

struct Player {
    void jump();
    void jog();
};

void Player::jump() {}

int main() {
    Player p;
    khy::Key k = khy::Key::Escape;
    p.jum();
    return missingCounter;
}
