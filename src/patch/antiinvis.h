#pragma once

class Player;
class Token;

bool StopUnitAttack(Player* attacker, Token* target);
bool StopMageCast(Player* attacker, Token* target);
bool StopUnitCast(Player* attacker, Token* target);
