#pragma once

#include "CCharacter.h"
#include "server_id.h"

const int MERGE_COUNT = 2;

// Merge identical quest items into a better one.
// The items need to appear in the bag consecutively.
void MergeItems(CItemList& bag, ServerIDType server_id);
