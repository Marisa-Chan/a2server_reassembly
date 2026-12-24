#include "core/ip_filter.h"

#include "core/fs_util.h"
#include "core/parse_util.h"

#include <fstream>

namespace IPFilter {

void IPAddress::FromString(const std::string& str) {
    if (str.length() == 40) {
        this->Address = ToLower(str);
        this->Addr = 0;
        this->Masked = 0;
        this->Mask = 0;
        return;
    }

    uint32_t mask = 0;
    std::vector<std::string> addr = Explode(str, "/");
    if (addr.size() == 2) {
        mask = StrToUInt(addr[1]);
        if (mask > 32) {
            mask = 32;
        }
    } else if (addr.size() == 1) {
        mask = 32;
    } else {
        this->Address.clear();
        this->Addr = 0;
        this->Masked = 0;
        this->Mask = 0;
        return;
    }

    std::vector<std::string> at = Explode(addr[0], ".");
    if (at.size() != 4) {
        this->Address.clear();
        this->Addr = 0;
        this->Masked = 0;
        this->Mask = 0;
        return;
    }

    uint8_t oc1 = static_cast<uint8_t>(StrToUInt(at[0]));
    uint8_t oc2 = static_cast<uint8_t>(StrToUInt(at[1]));
    uint8_t oc3 = static_cast<uint8_t>(StrToUInt(at[2]));
    uint8_t oc4 = static_cast<uint8_t>(StrToUInt(at[3]));
    this->Addr = (static_cast<uint32_t>(oc1) << 24)
               | (static_cast<uint32_t>(oc2) << 16)
               | (static_cast<uint32_t>(oc3) << 8)
               | static_cast<uint32_t>(oc4);
    this->Address = addr[0];

    uint32_t lmask = 0;
    for (uint32_t i = 0; i < mask; ++i) {
        lmask |= (1u << (31 - i));
    }
    this->Masked = this->Addr & lmask;
    this->Mask = lmask;
}

void IPFFile::ReadIPF(const std::string& input, bool filename) {
    std::vector<std::string> vs;
    if (filename) {
        std::ifstream f_temp(FsResolvePath(input).c_str(), std::ios::in);
        if (!f_temp.is_open()) {
            return;
        }
        std::string token;
        while (f_temp >> token) {
            vs.push_back(Trim(token));
        }
    } else {
        vs = Explode(input, "\n");
    }

    std::vector<IPFEntry> ret;
    for (size_t i = 0; i < vs.size(); ++i) {
        std::string str = vs[i];
        size_t cid = str.find(';');
        if (cid != std::string::npos) {
            str.erase(cid);
        }
        cid = str.find("//");
        if (cid != std::string::npos) {
            str.erase(cid);
        }
        cid = str.find('#');
        if (cid != std::string::npos) {
            str.erase(cid);
        }

        str = Trim(str);
        if (str.length() < 8) {
            continue;
        }

        char action = str[0];
        str.erase(0, 1);

        IPFEntry ent;
        if (action == '+') {
            ent.Action = 1;
        } else if (action == '-') {
            ent.Action = -1;
        } else if (action == '@') {
            ent.Action = 3;
        } else if (action == '%') {
            ent.Action = 2;
        } else if (action == '~') {
            ent.Action = -10;
        } else if (action == ':') {
            ent.Action = -100;
        } else {
            continue;
        }

        if (ent.Action > 1) {
            size_t in_adm = str.find('!');
            if (in_adm == std::string::npos) {
                continue;
            }
            ent.Access = str.substr(0, in_adm);
            str.erase(0, in_adm + 1);
        }

        ent.Address.FromString(str);
        ret.push_back(ent);
    }
    this->Entries = std::move(ret);
}

int32_t IPFFile::CheckAddress(const std::string& addr, std::string& access) const {
    IPAddress caddr;
    caddr.FromString(addr);
    for (const IPFEntry& ent : this->Entries) {
        if (ent.Address.Masked == (caddr.Addr & ent.Address.Mask)) {
            if (ent.Action > 1) {
                access.assign(Trim(ent.Access));
            }
            return ent.Action;
        }
    }
    return 0;
}

int32_t IPFFile::CheckAddress(const std::string& addr) const {
    std::string unused_access;
    return this->CheckAddress(addr, unused_access);
}

int32_t IPFFile::CheckUUID(const std::string& uuid) const {
    std::string norm = Trim(ToLower(uuid));
    for (const IPFEntry& ent : this->Entries) {
        if (ent.Address.Masked == 0 &&
            ent.Address.Mask == 0 &&
            ent.Address.Addr == 0 &&
            ent.Address.Address.length() == 40) {
            if (norm == ent.Address.Address) {
                return ent.Action;
            }
        }
    }
    return 0;
}

} // namespace IPFilter
