// The public keys a release must be signed with for the game to install it.
//
// Each is the base64 line of `openssl pkey -in key.pem -pubout` for an
// Ed25519 key; the private half is the RELEASE_SIGNING_KEY secret that the
// Release workflow signs with (see packaging/sign.sh). To change keys, add
// the new one here, publish a release signed with the old key, then move
// the secret to the new key and remove the old one here. A copy whose list
// holds no key the secret matches can't be updated except by reinstalling.
#pragma once

namespace update {

inline constexpr const char* kReleaseKeys[] = {
    nullptr,  // Andy's key goes here
};

}  // namespace update
