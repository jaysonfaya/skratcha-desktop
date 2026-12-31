#pragma once
#include "../../plugin/src/skr_phone_link.h"   // shared with the MPC plugin
namespace skrdesk { class PhoneLink : public PhoneLinkT<mpc::Plugin> { public: explicit PhoneLink(mpc::Plugin& p) : PhoneLinkT<mpc::Plugin>(p) {} }; }
