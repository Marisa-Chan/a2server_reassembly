#include "logic.h"

#include <cstring>

// 5afc9c (client: 57de0c)
TriggerAction::TriggerAction() {
    memset(this, 0, sizeof(TriggerAction));
}

// 5afc1d (client: 57dd8d)
TriggerCheck::TriggerCheck() {
    memset(this, 0, sizeof(TriggerCheck));
    this->exec_once = 1;
}

// 5afc6f (client: 57dddf)
TriggerCheck& TriggerCheck::operator=(const TriggerCheck& other) {
    memcpy(this, &other, sizeof(TriggerCheck));
    return *this;
}

// 5afd79 (client: 57dee9)
Trigger::Trigger() {
    memset(this, 0, sizeof(Trigger));
    this->checks = new std::list<Check>();
    this->actions = new std::list<int32_t>();
}

// 5afe3d (client: 57dfad)
Trigger::~Trigger() {
    delete this->checks;
    delete this->actions;
}

// 5b006e (client: 57e1de)
Trigger& Trigger::operator=(const Trigger& other) {
    memcpy(this, &other, sizeof(Trigger));
    this->checks = new std::list<Check>();
    this->actions = new std::list<int32_t>();
    for (auto it = other.checks->begin(); it != other.checks->end();) {
        Check& check = *it++;
        this->checks->push_back(check);
    }
    for (auto it = other.actions->begin(); it != other.actions->end();) {
        int32_t action = *it++;
        this->actions->push_back(action);
    }
    return *this;
}

// 5b681a (client: 58498a) - Serialize
void ScriptSettings::Serialize(BinaryArchive& ar) {
    if (ar.IsStoring()) {
        ar.Write(this, sizeof(ScriptSettings));
    } else {
        ar.Read(this, sizeof(ScriptSettings));
    }
}
