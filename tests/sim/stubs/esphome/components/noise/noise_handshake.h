#pragma once
#include <cstdint>
#include <cstddef>
struct NoiseCipherState{};struct NoiseBuffer{size_t size;};
inline void noise_buffer_init(NoiseBuffer&){}
inline void noise_buffer_set_inout(NoiseBuffer&,uint8_t*,size_t,size_t){}
int noise_cipherstate_encrypt(NoiseCipherState*,NoiseBuffer*);int noise_cipherstate_decrypt(NoiseCipherState*,NoiseBuffer*);int noise_cipherstate_free(NoiseCipherState*);
namespace esphome::noise{class NoiseContext{public:void set_psk(const uint8_t*);};class NoiseResponderHandshake{public: enum class Action{ACTION_WRITE};int init(NoiseContext&,const uint8_t*,size_t);int read_message(const uint8_t*,size_t);Action action();int write_message(uint8_t*,size_t,size_t&);int split(NoiseCipherState*&,NoiseCipherState*&);};}

// Declaration-only noise-c adapter. No cryptographic implementation in simulator.
struct NoiseHandshakeState{};
constexpr int NOISE_ROLE_RESPONDER=1,NOISE_ACTION_WRITE_MESSAGE=2;
inline void noise_buffer_set_input(NoiseBuffer&,uint8_t*,size_t){}
inline void noise_buffer_set_output(NoiseBuffer&,uint8_t*,size_t){}
struct NoiseProtocolId{int prefix_id,pattern_id,modifier_ids[4],dh_id,cipher_id,hash_id,hybrid_id;};
constexpr int NOISE_PREFIX_STANDARD=1,NOISE_PATTERN_NN=2,NOISE_MODIFIER_PSK0=3,NOISE_DH_CURVE25519=4,NOISE_CIPHER_CHACHAPOLY=5,NOISE_HASH_SHA256=6,NOISE_DH_NONE=0;
int noise_handshakestate_new_by_id(NoiseHandshakeState**,const NoiseProtocolId*,int);
int noise_handshakestate_set_pre_shared_key(NoiseHandshakeState*,const uint8_t*,size_t);
int noise_handshakestate_set_prologue(NoiseHandshakeState*,const uint8_t*,size_t);
int noise_handshakestate_start(NoiseHandshakeState*);
int noise_handshakestate_read_message(NoiseHandshakeState*,NoiseBuffer*,NoiseBuffer*);
int noise_handshakestate_get_action(NoiseHandshakeState*);
int noise_handshakestate_write_message(NoiseHandshakeState*,NoiseBuffer*,NoiseBuffer*);
int noise_handshakestate_split(NoiseHandshakeState*,NoiseCipherState**,NoiseCipherState**);
int noise_handshakestate_free(NoiseHandshakeState*);
