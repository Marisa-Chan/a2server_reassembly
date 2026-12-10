#include "director.h"

#include "shop.h"

thread_local Director* g_Director = nullptr;

Director::Director()
    : hat_connector(0),
      net_main(1),
      net_local(0),
      ll_driver(Allods2GUID, &this->net_main),
      hat_ll_driver(Allods2GUID, &this->hat_connector) {
    this->ll_driver.director = this;
    this->hat_ll_driver.director = this;
}

Director::~Director() {
    if (this->ctl.control_thread.joinable()) {
        this->ctl.stop_event.Set();
        this->ctl.control_thread.join();
    }
    if (this->server_instance_mutex != nullptr) {
        ReleaseMutex(this->server_instance_mutex);
        CloseHandle(this->server_instance_mutex);
        this->server_instance_mutex = nullptr;
    }
}

Shop& Director::DefaultShop() {
    if (!this->default_shop) {
        ScopedDirector guard(this);
        this->default_shop = std::make_unique<Shop>();
    }
    return *this->default_shop;
}

void Director::ResetDefaultShop() {
    this->default_shop.reset();
}

Director& GetPrimaryDirector() {
    static Director primary;
    return primary;
}

void InitPrimaryDirector() {
    g_Director = &GetPrimaryDirector();
}
