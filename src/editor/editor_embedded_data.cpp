#include "editor/editor_embedded_data.h"


#include <afx.h>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "editor/editor_templates.h"
#include "file.h"

namespace {

const char kEmbeddedChecksIni[] =
    "[Global]\n"
    "\n"
    "Total_Groups = 27\n"
    "\n"
    "[Group1]\n"
    "Name=How many units contains this group\n"
    "ID=1\n"
    "\n"
    "Par0_NAME=Group\n"
    "Par0_Value=Target_Group\n"
    "\n"
    "[Group2]\n"
    "Name=Is unit in a box\n"
    "ID=2\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=X left\n"
    "Par1_Value=X\n"
    "\n"
    "Par2_NAME=Y upper\n"
    "Par2_Value=Y\n"
    "\n"
    "Par3_NAME=X right\n"
    "Par3_Value=X\n"
    "\n"
    "Par4_NAME=Y lower\n"
    "Par4_Value=Y\n"
    "\n"
    "\n"
    "[Group3]\n"
    "Name=Is unit in a circle\n"
    "ID=3\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=X\n"
    "Par1_Value=X\n"
    "\n"
    "Par2_NAME=Y\n"
    "Par2_Value=Y\n"
    "\n"
    "Par3_NAME=Circle radius\n"
    "Par3_Value=int\n"
    "\n"
    "[Group4]\n"
    "Name=Get unit parameter\n"
    "ID=4\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=Parameter\n"
    "Par1_Value=Enum1\n"
    "\n"
    "Enum1_NAME=Health\n"
    "Enum1_Value=6\n"
    "\n"
    "[Group5]\n"
    "Name=Is unit alive?\n"
    "ID=5\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "[Group6]\n"
    "Name=Distance between units\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=First unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=Second unit\n"
    "Par1_Value=Target_Unit\n"
    "\n"
    "[Group7]\n"
    "Name=Distance from point to unit\n"
    "ID=7\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=X\n"
    "Par1_Value=X\n"
    "\n"
    "Par2_NAME=Y\n"
    "Par2_Value=Y\n"
    "\n"
    "[Group8]\n"
    "Name=How many units this player have\n"
    "ID=8\n"
    "\n"
    "Par0_NAME=Player\n"
    "Par0_Value=Target_Player\n"
    "\n"
    "[Group9]\n"
    "Name=Constant Value\n"
    "ID=65538\n"
    "\n"
    "Par0_Name=Value\n"
    "Par0_Value=int\n"
    "\n"
    "[Group10]\n"
    "Name=Distance to nearest units of player\n"
    "ID=15\n"
    "\n"
    "Par0_Name=Player\n"
    "Par0_Value=Target_Player\n"
    "\n"
    "Par1_NAME=X\n"
    "Par1_Value=X\n"
    "\n"
    "Par2_NAME=Y\n"
    "Par2_Value=Y\n"
    "\n"
    "[Group11]\n"
    "Name=TRUE\n"
    "ID=65538\n"
    "\n"
    "Par0_Name=Const\n"
    "Par0_Value=1\n"
    "\n"
    "[Group12]\n"
    "Name=FALSE\n"
    "ID=65538\n"
    "\n"
    "Par0_Name=Const\n"
    "Par0_Value=0\n"
    "\n"
    "[Group13]\n"
    "Name=Is unit make attack\n"
    "ID=9\n"
    "\n"
    "Par0_Name=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "[Group14]\n"
    "Name=Get diplomacy\n"
    "ID=10\n"
    "\n"
    "Par0_Name=Player 1\n"
    "Par0_Value=Target_Player\n"
    "\n"
    "Par1_Name=Player 2\n"
    "Par1_Value=Target_Player\n"
    "\n"
    "[Group15]\n"
    "Name=Get sack\n"
    "ID=14\n"
    "\n"
    "Par0_NAME=X\n"
    "Par0_Value=X\n"
    "\n"
    "Par1_NAME=Y\n"
    "Par1_Value=Y\n"
    "\n"
    "[Group16]\n"
    "Name=Item to point\n"
    "ID=16\n"
    "\n"
    "Par0_Name=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_Name=Item\n"
    "Par1_Value=Target_Item\n"
    "\n"
    "Par2_NAME=X\n"
    "Par2_Value=X\n"
    "\n"
    "Par3_NAME=Y\n"
    "Par3_Value=Y\n"
    "\n"
    "[Group17]\n"
    "Name=Item in inventory\n"
    "ID=17\n"
    "\n"
    "Par0_Name=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_Name=Item\n"
    "Par1_Value=Target_Item\n"
    "\n"
    "[Group18]\n"
    "Name=VIP\n"
    "ID=18\n"
    "\n"
    "Par0_Name=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "[Group19]\n"
    "Name=Return value of variable\n"
    "ID=19\n"
    "\n"
    "Par0_Name=Variable\n"
    "Par0_Value=int\n"
    "\n"
    "[Group20]\n"
    "Name=How many buildings this player have\n"
    "ID=20\n"
    "\n"
    "Par0_Name=Player\n"
    "Par0_Value=Target_Player\n"
    "\n"
    "[Group21]\n"
    "Name=Health of building\n"
    "ID=21\n"
    "\n"
    "Par0_Name=Building's id\n"
    "Par0_Value=Target_Structure\n"
    "\n"
    "[Group22]\n"
    "Name=Teleportation\n"
    "ID=22\n"
    "\n"
    "Par0_NAME=From X\n"
    "Par0_Value=X\n"
    "\n"
    "Par1_NAME=From Y\n"
    "Par1_Value=Y\n"
    "\n"
    "Par2_NAME=To X\n"
    "Par2_Value=X\n"
    "\n"
    "Par3_NAME=To Y\n"
    "Par3_Value=Y\n"
    "\n"
    "\n"
    "[Group23]\n"
    "Name=Get Scenario Variable\n"
    "ID=23\n"
    "\n"
    "Par0_NAME=Number of variable\n"
    "Par0_Value=int\n"
    "\n"
    "[Group24]\n"
    "Name=Get Subobjective\n"
    "ID=24\n"
    "\n"
    "Par0_NAME=Number of subobjective\n"
    "Par0_Value=int\n"
    "\n"
    "[Group25]\n"
    "Name=Spell on Tile\n"
    "ID=25\n"
    "\n"
    "Par0_NAME=X\n"
    "Par0_Value=X\n"
    "\n"
    "Par1_NAME=Y\n"
    "Par1_Value=Y\n"
    "\n"
    "Par2_NAME=Spell layer\n"
    "Par2_Value=int\n"
    "\n"
    "[Group26]\n"
    "Name=Spell on Unit\n"
    "ID=26\n"
    "\n"
    "Par0_Name=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_Name=Spell\n"
    "Par1_Value=int\n"
    "\n"
    "[Group27]\n"
    "Name=Centered on Tile\n"
    "ID=27\n"
    "\n"
    "Par0_Name=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=X\n"
    "Par1_Value=X\n"
    "\n"
    "Par2_NAME=Y\n"
    "Par2_Value=Y\n"
    "\n";

const char kEmbeddedInstantsIni[] =
    "[Global]\n"
    "\n"
    "Total_Groups = 49\n"
    "\n"
    ";[Group1]\n"
    ";Name=Lalala\n"
    ";ID=1\n"
    ";SelfDestruct = 1\n"
    ";Par0_NAME=Command\n"
    ";Par0_Value=Enum0\n"
    ";\n"
    ";Enum0_NAME=A, b, c, d\n"
    ";Enum0_Value=1, 2, 5, 6\n"
    ";\n"
    ";Par1_NAME=LaLaLa\n"
    ";Par1_Type=Target_Unit\n"
    "\n"
    "\n"
    "[Group1]\n"
    "Name=Increment mission stage\n"
    "ID=1\n"
    "\n"
    "[Group2]\n"
    "Name=Send message\n"
    "ID=2\n"
    "\n"
    "Par0_NAME=Message number\n"
    "Par0_Value=int\n"
    "\n"
    "[Group3]\n"
    "Name=Set value to variable\n"
    "ID=3\n"
    "\n"
    "Par0_NAME=Variable\n"
    "Par0_Value=int\n"
    "\n"
    "Par1_NAME=Value\n"
    "Par1_Value=int\n"
    "\n"
    "[Group4]\n"
    "Name=Force \"Mission Complete\" state\n"
    "ID=4\n"
    "\n"
    "[Group5]\n"
    "Name=Force \"Mission Fail\" state\n"
    "ID=5\n"
    "\n"
    "Par0_NAME=Cause number\n"
    "Par0_Value=int\n"
    "\n"
    "[Group6]\n"
    "Name=Set formation\n"
    "ID=7\n"
    "\n"
    "Par0_NAME=Player\n"
    "Par0_Value=Target_Player\n"
    "\n"
    "Par1_NAME=Formation\n"
    "Par1_Value=int\n"
    "\n"
    "[Group7]\n"
    "Name=Increment variable\n"
    "ID=8\n"
    "\n"
    "Par0_NAME=Variable\n"
    "Par0_Value=int\n"
    "\n"
    "[Group8]\n"
    "Name=Change diplomacy\n"
    "ID=10\n"
    "\n"
    "Par0_NAME=First player\n"
    "Par0_Value=int\n"
    "\n"
    "Par1_NAME=Second Player\n"
    "Par1_Value=int\n"
    "\n"
    "Par2_NAME=Diplomacy\n"
    "Par2_Value=int\n"
    "\n"
    "; For group command ( #6 )\n"
    "\n"
    "[Group9]\n"
    "Name=Group Command : Guard\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=1\n"
    "\n"
    "Par1_NAME=Guard range\n"
    "Par1_Value=int\n"
    "\n"
    "Par9_NAME=Group\n"
    "Par9_Value=Target_Group\n"
    "\n"
    "[Group10]\n"
    "Name=Group Command : Swarm\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=2\n"
    "\n"
    "Par1_NAME=X\n"
    "Par1_Value=X\n"
    "\n"
    "Par2_NAME=Y\n"
    "Par2_Value=Y\n"
    "\n"
    "Par9_NAME=Group\n"
    "Par9_Value=Target_Group\n"
    "\n"
    "[Group11]\n"
    "Name=Group Command : Stand Ground\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=3\n"
    "\n"
    "Par9_NAME=Group\n"
    "Par9_Value=Target_Group\n"
    "\n"
    "[Group12]\n"
    "Name=Group Command : Move\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=4\n"
    "\n"
    "Par1_NAME=X\n"
    "Par1_Value=X\n"
    "\n"
    "Par2_NAME=Y\n"
    "Par2_Value=Y\n"
    "\n"
    "Par9_NAME=Group\n"
    "Par9_Value=Target_Group\n"
    "\n"
    "[Group13]\n"
    "Name=Group Command : Swarm 2\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=5\n"
    "\n"
    "Par1_NAME=X\n"
    "Par1_Value=X\n"
    "\n"
    "Par2_NAME=Y\n"
    "Par2_Value=Y\n"
    "\n"
    "Par9_NAME=Group\n"
    "Par9_Value=Target_Group\n"
    "\n"
    "[Group14]\n"
    "Name=Group Command : Attack\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=10\n"
    "\n"
    "Par1_NAME=Victim\n"
    "Par1_Value=Target_Unit\n"
    "\n"
    "Par9_NAME=Group\n"
    "Par9_Value=Target_Group\n"
    "\n"
    "[Group15]\n"
    "Name=Group Command : Defend\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=11\n"
    "\n"
    "Par1_NAME=Unit to defend\n"
    "Par1_Value=Target_Unit\n"
    "\n"
    "Par2_NAME=Follow range\n"
    "Par2_Value=int\n"
    "\n"
    "Par9_NAME=Group\n"
    "Par9_Value=Target_Group\n"
    "\n"
    "[Group16]\n"
    "Name=Group Command : Patrol\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=14\n"
    "\n"
    "Par1_NAME=X\n"
    "Par1_Value=X\n"
    "\n"
    "Par2_NAME=Y\n"
    "Par2_Value=Y\n"
    "\n"
    "Par9_NAME=Group\n"
    "Par9_Value=Target_Group\n"
    "\n"
    "[Group17]\n"
    "Name=Drop Location\n"
    "ID=65538\n"
    "\n"
    "Par0_NAME=X\n"
    "Par0_Value=X\n"
    "\n"
    "Par1_NAME=Y\n"
    "Par1_Value=Y\n"
    "\n"
    "[Group18]\n"
    "Name=Outpost (Repopper)\n"
    "ID=65539\n"
    "\n"
    "Par0_NAME=X\n"
    "Par0_Value=X\n"
    "\n"
    "Par1_NAME=Y\n"
    "Par1_Value=Y\n"
    "\n"
    "Par2_NAME=Radius\n"
    "Par2_Value=int\n"
    "\n"
    "Par3_NAME=Repop delay\n"
    "Par3_Value=int\n"
    "\n"
    "Par4_NAME=Repop group\n"
    "Par4_Value=Target_Group\n"
    "\n"
    "[Group19]\n"
    "Name=Change unit's owner\n"
    "ID=19\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=New owner ( player )\n"
    "Par1_Value=Target_Player\n"
    "\n"
    "[Group20]\n"
    "Name=Drop all\n"
    "ID=20\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "[Group21]\n"
    "Name=Make spell effect\n"
    "ID=21\n"
    "\n"
    "Par0_NAME=From X\n"
    "Par0_Value=X\n"
    "\n"
    "Par1_NAME=From Y\n"
    "Par1_Value=Y\n"
    "\n"
    "Par2_NAME=To X\n"
    "Par2_Value=X\n"
    "\n"
    "Par3_NAME=To Y\n"
    "Par3_Value=Y\n"
    "\n"
    "Par4_NAME=Spell\n"
    "Par4_Value=int\n"
    "\n"
    "Par5_NAME=Power/skill\n"
    "Par5_Value=int\n"
    "\n"
    "[Group22]\n"
    "Name=Change group's owner\n"
    "ID=22\n"
    "\n"
    "Par0_NAME=Group\n"
    "Par0_Value=Target_Group\n"
    "\n"
    "Par1_NAME=New owner ( player )\n"
    "Par1_Value=Target_Player\n"
    "\n"
    "[Group23]\n"
    "Name=Group Command : Follow\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=15\n"
    "\n"
    "Par1_NAME=Group\n"
    "Par1_Value=Target_Group\n"
    "\n"
    "Par2_NAME=Unit to defend\n"
    "Par2_Value=Target_Unit\n"
    "\n"
    "Par3_NAME=Follow range\n"
    "Par3_Value=int\n"
    "\n"
    "[Group24]\n"
    "Name=Add item to unit's inventory\n"
    "ID=12\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=Item\n"
    "Par1_Value=Target_Item\n"
    "\n"
    "[Group25]\n"
    "Name=Remove item from unit's inventory\n"
    "ID=13\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=Item\n"
    "Par1_Value=Target_Item\n"
    "\n"
    "[Group26]\n"
    "Name=Give item from one unit to another\n"
    "ID=11\n"
    "\n"
    "Par0_NAME=From unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=To unit\n"
    "Par1_Value=Target_Unit\n"
    "\n"
    "Par2_NAME=Item\n"
    "Par2_Value=Target_Item\n"
    "\n"
    "[Group27]\n"
    "Name=Phase in unit\n"
    "ID=17\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "[Group28]\n"
    "Name=Phase out unit\n"
    "ID=16\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "[Group29]\n"
    "Name=Polymorph unit\n"
    "ID=18\n"
    "\n"
    "Par0_NAME=Unit's true form\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=Unit's polymorphed form\n"
    "Par1_Value=Target_Unit\n"
    "\n"
    "[Group30]\n"
    "Name=Give money to player\n"
    "ID=23\n"
    "\n"
    "Par0_NAME=Lucky Player\n"
    "Par0_Value=Target_Player\n"
    "\n"
    "Par1_NAME=Money\n"
    "Par1_Value=int\n"
    "\n"
    "[Group31]\n"
    "Name=Cast spell to unit\n"
    "ID=24\n"
    "\n"
    "Par0_NAME=From X\n"
    "Par0_Value=X\n"
    "\n"
    "Par1_NAME=From Y\n"
    "Par1_Value=Y\n"
    "\n"
    "Par2_NAME=Unit\n"
    "Par2_Value=Target_Unit\n"
    "\n"
    "Par3_NAME=Spell\n"
    "Par3_Value=int\n"
    "\n"
    "Par4_NAME=Power/skill\n"
    "Par4_Value=int\n"
    "\n"
    "[Group32]\n"
    "Name=Set trap\n"
    "ID=25\n"
    "\n"
    "Par0_NAME=Spell\n"
    "Par0_Value=int\n"
    "\n"
    "Par1_NAME=Power/skill\n"
    "Par1_Value=int\n"
    "\n"
    "Par2_NAME=Trigger X\n"
    "Par2_Value=X\n"
    "\n"
    "Par3_NAME=Trigger Y\n"
    "Par3_Value=Y\n"
    "\n"
    "Par4_NAME=Source X\n"
    "Par4_Value=X\n"
    "\n"
    "Par5_NAME=Source Y\n"
    "Par5_Value=Y\n"
    "\n"
    "Par6_NAME=Target X\n"
    "Par6_Value=X\n"
    "\n"
    "Par7_NAME=Target Y\n"
    "Par7_Value=Y\n"
    "\n"
    "[Group33]\n"
    "Name=Set building's health\n"
    "ID=26\n"
    "\n"
    "Par0_NAME=Building's id\n"
    "Par0_Value=Target_Building\n"
    "\n"
    "Par1_NAME=Health\n"
    "Par1_Value=int\n"
    "\n"
    "[Group34]\n"
    "Name=Teleport unit\n"
    "ID=27\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=X\n"
    "Par1_Value=X\n"
    "\n"
    "Par2_NAME=Y\n"
    "Par2_Value=Y\n"
    "\n"
    "[Group35]\n"
    "Name=Group Command : Roam\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=17\n"
    "\n"
    "Par9_NAME=Group\n"
    "Par9_Value=Target_Group\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "[Group36]\n"
    "Name=Give All\n"
    "ID=28\n"
    "\n"
    "Par0_NAME=Giving Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=Taking Unit\n"
    "Par1_Value=Target_Unit\n"
    "\n"
    "[Group37]\n"
    "Name=Tile Spell Duration\n"
    "ID=29\n"
    "\n"
    "Par0_NAME=X\n"
    "Par0_Value=X\n"
    "\n"
    "Par1_NAME=Y\n"
    "Par1_Value=Y\n"
    "\n"
    "Par2_NAME=Spell\n"
    "Par2_Value=int\n"
    "\n"
    "Par3_NAME=Duration\n"
    "Par3_Value=int\n"
    "\n"
    "[Group38]\n"
    "Name=Unit Spell Duration\n"
    "ID=30\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=Spell\n"
    "Par1_Value=int\n"
    "\n"
    "Par2_NAME=Duration\n"
    "Par2_Value=int\n"
    "\n"
    "[Group39]\n"
    "Name=Repop Delay\n"
    "ID=31\n"
    "\n"
    "Par0_NAME=Group ID\n"
    "Par0_Value=int\n"
    "\n"
    "Par1_NAME=Delay\n"
    "Par1_Value=int\n"
    "\n"
    "[Group40]\n"
    "Name=Phase Out Group\n"
    "ID=32\n"
    "\n"
    "Par0_NAME=Group\n"
    "Par0_Value=Target_Group\n"
    "\n"
    "[Group41]\n"
    "Name=Phase In Group\n"
    "ID=33\n"
    "\n"
    "Par0_NAME=Group\n"
    "Par0_Value=Target_Group\n"
    "\n"
    "[Group42]\n"
    "Name=Set Unit Parameter\n"
    "ID=34\n"
    "\n"
    "Par0_NAME=Unit\n"
    "Par0_Value=Target_Unit\n"
    "\n"
    "Par1_NAME=Parameter\n"
    "Par1_Value=int\n"
    "\n"
    "Par2_NAME=New value\n"
    "Par2_Value=int\n"
    "\n"
    "[Group43]\n"
    "Name=Change next music to\n"
    "ID=65540\n"
    "\n"
    "Par0_NAME=Theme number\n"
    "Par0_Value=int\n"
    "\n"
    "[Group44]\n"
    "Name=Set Scenario Variable\n"
    "ID=35\n"
    "\n"
    "Par0_NAME=Variable to set\n"
    "Par0_Value=int\n"
    "\n"
    "Par1_NAME=Value\n"
    "Par1_Value=int\n"
    "\n"
    "[Group45]\n"
    "Name=Group Command : Dwell\n"
    "ID=6\n"
    "\n"
    "Par0_NAME=Const\n"
    "Par0_Value=18\n"
    "\n"
    "Par1_NAME=Guard range\n"
    "Par1_Value=int\n"
    "\n"
    "Par9_NAME=Group\n"
    "Par9_Value=Target_Group\n"
    "\n"
    "[Group46]\n"
    "Name=Set Subobjective\n"
    "ID=36\n"
    "\n"
    "Par0_NAME=Subobjective number\n"
    "Par0_Value=int\n"
    "\n"
    "Par1_NAME=Value\n"
    "Par1_Value=int\n"
    "\n"
    "[Group47]\n"
    "Name=Set music node\n"
    "ID=37\n"
    "\n"
    "Par0_NAME=X\n"
    "Par0_Value=X\n"
    "\n"
    "Par1_NAME=Y\n"
    "Par1_Value=Y\n"
    "\n"
    "Par2_NAME=Music #1\n"
    "Par2_Value=int\n"
    "\n"
    "Par3_NAME=Music #2\n"
    "Par3_Value=int\n"
    "\n"
    "Par4_NAME=Music #3\n"
    "Par4_Value=int\n"
    "\n"
    "Par5_NAME=Music #4\n"
    "Par5_Value=int\n"
    "\n"
    "Par6_NAME=Music #5\n"
    "Par6_Value=int\n"
    "\n"
    "Par7_NAME=Music #6\n"
    "Par7_Value=int\n"
    "\n"
    "[Group48]\n"
    "Name=Remove item from everybody's inventory\n"
    "ID=38\n"
    "\n"
    "Par0_NAME=Item\n"
    "Par0_Value=Target_Item\n"
    "\n"
    "[Group49]\n"
    "Name=Suspend group\n"
    "ID=39\n"
    "\n"
    "Par0_NAME=Group\n"
    "Par0_Value=Target_Group\n"
    "\n";

const char kEmbeddedMusicIni[] =
    "[Global]\n"
    "Count=17\n"
    "Melody1=In Restless Waiting\n"
    "Melody2=Astral Threat\n"
    "Melody3=War of Druids\n"
    "Melody4=Tragedy of Battle\n"
    "Melody5=Ancient Woods\n"
    "Melody6=The Axe Song\n"
    "Melody7=Desert\n"
    "Melody8=The Sword Song\n"
    "Melody9=Mysterious Land\n"
    "Melody10=A Long Way\n"
    "Melody11=War of Orcs\n"
    "Melody12=Cold fury\n"
    "Melody13=War of Zombies\n"
    "Melody14=Graveyard\n"
    "Melody15=Plagat\n"
    "Melody16=Druids dwelling\n"
    "Melody17=Kaarg\n"
    "\n";

void TrimWhitespace(std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    s = s.substr(start, end - start);
}

void ReadTableLine(CArchive& ar, CString& out_name, CDWordArray& out_vals) {
    ar >> out_name;
    out_vals.Serialize(ar);
}

void SkipMatShapeArray(CArchive& ar) {
    int32_t count = 0;
    ar >> count;
    CString name;
    uint8_t data[0x48];
    for (int32_t i = 0; i < count; ++i) {
        ar >> name;
        ar.Read(data, sizeof(data));
    }
}

void SkipWorldEquipArray(CArchive& ar) {
    int32_t count = 0;
    ar >> count;
    CString name;
    CDWordArray vals;
    uint8_t matrix[14];
    CStringArray str_arr;
    for (int32_t i = 1; i < count; ++i) {
        ReadTableLine(ar, name, vals);
        ar.Read(matrix, sizeof(matrix));
        str_arr.RemoveAll();
        str_arr.Serialize(ar);
    }
}

} // namespace

bool EditorIniReader::LoadWithFallback(const char* file_path, EditorEmbeddedIni fallback) {
    this->entries.RemoveAll();

    if (file_path != nullptr && file_path[0] != '\0') {
        DWORD attr = ::GetFileAttributesA(file_path);
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            CFile f;
            if (f.Open(file_path, CFile::modeRead | CFile::shareDenyWrite)) {
                ULONGLONG len = f.GetLength();
                if (len > 0 && len < 16 * 1024 * 1024) {
                    std::vector<char> buf(static_cast<size_t>(len));
                    UINT got = f.Read(buf.data(), static_cast<UINT>(len));
                    this->ParseBuffer(buf.data(), got);
                    return true;
                }
            }
        }
    }

    const char* embedded = nullptr;
    switch (fallback) {
    case EditorEmbeddedIni::Checks:
        embedded = kEmbeddedChecksIni;
        break;
    case EditorEmbeddedIni::Instants:
        embedded = kEmbeddedInstantsIni;
        break;
    case EditorEmbeddedIni::Music:
        embedded = kEmbeddedMusicIni;
        break;
    }
    if (embedded != nullptr) {
        this->ParseBuffer(embedded, std::strlen(embedded));
        return true;
    }
    return false;
}

void EditorIniReader::ParseBuffer(const char* data, size_t len) {
    std::string cur_section;
    size_t pos = 0;
    while (pos < len) {
        size_t eol = pos;
        while (eol < len && data[eol] != '\n') {
            ++eol;
        }
        std::string line(data + pos, eol - pos);
        pos = (eol < len) ? (eol + 1) : len;

        TrimWhitespace(line);
        if (line.empty() || line[0] == ';') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            cur_section = line.substr(1, line.size() - 2);
            TrimWhitespace(cur_section);
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        TrimWhitespace(key);
        TrimWhitespace(val);
        if (val.size() >= 2 &&
            ((val.front() == '"' && val.back() == '"') || (val.front() == '\'' && val.back() == '\''))) {
            val = val.substr(1, val.size() - 2);
        }

        Entry e;
        e.section = cur_section.c_str();
        e.key = key.c_str();
        e.value = val.c_str();
        this->entries.Add(e);
    }
}

int32_t EditorIniReader::GetInt(const char* section, const char* key, int32_t default_val) const {
    char buf[64] = {};
    this->GetString(section, key, "", buf, sizeof(buf));
    if (buf[0] == '\0') {
        return default_val;
    }
    return std::atoi(buf);
}

void EditorIniReader::GetString(const char* section, const char* key, const char* default_val,
                                char* out_buf, size_t out_size) const {
    if (out_buf == nullptr || out_size == 0) {
        return;
    }
    const char* result = (default_val != nullptr) ? default_val : "";
    for (int32_t i = 0; i < this->entries.GetSize(); ++i) {
        const Entry& e = this->entries[i];
        if (::_stricmp(static_cast<const char*>(e.section), section) == 0 &&
            ::_stricmp(static_cast<const char*>(e.key), key) == 0) {
            result = static_cast<const char*>(e.value);
            break;
        }
    }
    std::strncpy(out_buf, result, out_size - 1);
    out_buf[out_size - 1] = '\0';
}

bool LoadUnitTemplatesFromDataBin(CArray<HumanTemplate*>& out_humans,
                                  CArray<MonsterTemplate*>& out_monsters) {
    ResArchiveFile file;
    if (!file.Open("world\\data\\data.bin", BinaryFile::kRead, nullptr)) {
        return false;
    }

    uint64_t len = file.GetLength();
    std::vector<uint8_t> buf(static_cast<size_t>(len));
    if (len > 0) {
        file.Read(buf.data(), static_cast<uint32_t>(len));
    }
    file.Close();

    CMemFile mem_file(buf.data(), static_cast<UINT>(buf.size()));
    CArchive ar(&mem_file, CArchive::load, 0x1000, nullptr);
    try {
        CStringArray display_names;
        CString tmp_str;
        CDWordArray tmp_vals;
        int32_t count = 0;

        // Material display names + shapes + materials
        display_names.RemoveAll();
        display_names.Serialize(ar);
        SkipMatShapeArray(ar);
        SkipMatShapeArray(ar);

        // Shape display names + magics
        display_names.RemoveAll();
        display_names.Serialize(ar);
        ar >> count;
        for (int32_t i = 0; i < count; ++i) {
            ReadTableLine(ar, tmp_str, tmp_vals);
        }

        // Armor display names + armors + shields + weapons
        display_names.RemoveAll();
        display_names.Serialize(ar);
        SkipWorldEquipArray(ar);
        SkipWorldEquipArray(ar);
        SkipWorldEquipArray(ar);

        // Magic display names + magic items
        display_names.RemoveAll();
        display_names.Serialize(ar);
        ar >> count;
        for (int32_t i = 1; i < count; ++i) {
            ReadTableLine(ar, tmp_str, tmp_vals);
            uint8_t b = 0;
            ar.Read(&b, 1);
            ar >> tmp_str;
        }

        // Weapon display names + monsters
        display_names.RemoveAll();
        display_names.Serialize(ar);
        ar >> count;
        for (int32_t i = 1; i < count; ++i) {
            CString name;
            CDWordArray vals;
            ReadTableLine(ar, name, vals);
            CString eq0;
            CString eq1;
            ar >> eq0;
            ar >> eq1;

            if (vals.GetSize() < 56 || name.IsEmpty()) {
                continue;
            }

            MonsterTemplate* mt = new MonsterTemplate();
            mt->name = name;
            mt->body = static_cast<int32_t>(vals[0]);
            mt->reaction = static_cast<int32_t>(vals[1]);
            mt->mind = static_cast<int32_t>(vals[2]);
            mt->spirit = static_cast<int32_t>(vals[3]);
            mt->health_max = static_cast<int32_t>(vals[4]);
            mt->health_regeneration = static_cast<int32_t>(vals[5]);
            mt->mana_max = static_cast<int32_t>(vals[6]);
            mt->mana_regeneration = static_cast<int32_t>(vals[7]);
            mt->speed = static_cast<int32_t>(vals[8]);
            mt->rotation_speed = static_cast<int32_t>(vals[9]);
            mt->vision = static_cast<int32_t>(vals[10]);
            mt->physical_min = static_cast<int32_t>(vals[11]);
            mt->physical_max = static_cast<int32_t>(vals[12]);
            mt->attack = static_cast<int32_t>(vals[14]);
            mt->defence = static_cast<int32_t>(vals[15]);
            mt->absorption = static_cast<int32_t>(vals[16]);
            mt->charge = static_cast<int32_t>(vals[17]);
            mt->relax = static_cast<int32_t>(vals[18]);
            for (int32_t k = 0; k < 5; ++k) {
                mt->protection_magic[k] = static_cast<int32_t>(vals[19 + k]);
            }
            for (int32_t k = 0; k < 5; ++k) {
                mt->protection_physical[k] = static_cast<int32_t>(vals[24 + k]);
            }
            mt->type_id = static_cast<int32_t>(vals[29]);
            mt->face = static_cast<int32_t>(vals[30]);
            mt->token_size = static_cast<int32_t>(vals[31]);
            mt->movement_type = static_cast<int32_t>(vals[32]);
            mt->dying_time = static_cast<int32_t>(vals[33]);
            mt->withdraw = static_cast<int32_t>(vals[34]);
            mt->wimpy = static_cast<int32_t>(vals[35]);
            mt->see_invisible = static_cast<int32_t>(vals[36]);
            mt->experience = static_cast<int32_t>(vals[37]);
            mt->treasure_gold = static_cast<int32_t>(vals[38]);
            mt->treasure_gold_min = static_cast<int32_t>(vals[39]);
            mt->treasure_gold_max = static_cast<int32_t>(vals[40]);
            mt->treasure_item = static_cast<int32_t>(vals[41]);
            mt->treasure_item_min = static_cast<int32_t>(vals[42]);
            mt->treasure_item_max = static_cast<int32_t>(vals[43]);
            mt->treasure_item_mask = static_cast<int32_t>(vals[44]);
            mt->not_used_0 = static_cast<int32_t>(vals[45]);
            mt->not_used_1 = static_cast<int32_t>(vals[46]);
            mt->power = static_cast<int32_t>(vals[47]);
            mt->spell_probability1 = static_cast<int32_t>(vals[49]);
            mt->spell_probability2 = static_cast<int32_t>(vals[51]);
            mt->spell_probability3 = static_cast<int32_t>(vals[53]);
            mt->spell_power = static_cast<int32_t>(vals[54]);
            mt->server_id = static_cast<int32_t>(vals[55]);
            out_monsters.Add(mt);
        }

        // Shield display names + humans
        display_names.RemoveAll();
        display_names.Serialize(ar);
        ar >> count;
        for (int32_t i = 1; i < count; ++i) {
            CString name;
            CDWordArray vals;
            ReadTableLine(ar, name, vals);
            CString eq[10];
            for (int32_t e = 0; e < 10; ++e) {
                ar >> eq[e];
            }

            if (vals.GetSize() < 25 || name.IsEmpty()) {
                continue;
            }

            HumanTemplate* ht = new HumanTemplate();
            ht->name = name;
            ht->body = static_cast<int32_t>(vals[0]);
            ht->reaction = static_cast<int32_t>(vals[1]);
            ht->mind = static_cast<int32_t>(vals[2]);
            ht->spirit = static_cast<int32_t>(vals[3]);
            ht->health_max = static_cast<int32_t>(vals[4]);
            ht->mana_max = static_cast<int32_t>(vals[5]);
            ht->speed = static_cast<int32_t>(vals[6]);
            ht->rotation_speed = static_cast<int32_t>(vals[7]);
            ht->scan_range = static_cast<int32_t>(vals[8]);
            ht->defence = static_cast<int32_t>(vals[9]);
            ht->skill_unarmed = static_cast<int32_t>(vals[10]);
            ht->skills[0] = static_cast<int32_t>(vals[11]);
            ht->skills[1] = static_cast<int32_t>(vals[12]);
            ht->skills[2] = static_cast<int32_t>(vals[13]);
            ht->skills[3] = static_cast<int32_t>(vals[14]);
            ht->skills[4] = static_cast<int32_t>(vals[15]);
            ht->type_id = static_cast<int32_t>(vals[16]);
            ht->face = static_cast<int32_t>(vals[17]);
            ht->gender = static_cast<int32_t>(vals[18]);
            ht->charge = static_cast<int32_t>(vals[19]);
            ht->relax = static_cast<int32_t>(vals[20]);
            ht->token_size = static_cast<int32_t>(vals[21]);
            ht->movement_type = static_cast<int32_t>(vals[22]);
            ht->dying_time = static_cast<int32_t>(vals[23]);
            ht->server_id = static_cast<int32_t>(vals[24]);
            out_humans.Add(ht);
        }

        ar.Close();
        return out_humans.GetSize() > 0 || out_monsters.GetSize() > 0;
    } catch (CArchiveException* e) {
        e->Delete();
        ar.Close();
        return false;
    }
}

