#pragma once

#include <string>

namespace cred_store {

// Load saved login and password from the OS credential store for the given
// target (e.g. "Allods2/HAT/hat.rom2.ru"). Returns true if found.
bool Load(const std::string& target, std::string& out_login, std::string& out_password);

// Persist login and password into the OS credential store for the given target.
// Returns true on success.
bool Save(const std::string& target, const std::string& login, const std::string& password);

// Delete saved credentials for the given target from the OS credential store.
// Returns true if deleted or already absent.
bool Delete(const std::string& target);

} // namespace cred_store
