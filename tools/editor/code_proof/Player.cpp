#include "kke/InputKeys.h"

struct Player {
    void jump();
    void jog();
};

void Player::jump() {}

int main() {
    Player p;
    kke::Key k = kke::Key::Escape;
    p.jum();
    return missingCounter;
}
