#pragma once
#include <cstdint>
#include <cstddef>
struct NoiseCipherState{};struct NoiseBuffer{size_t size;};
inline void noise_buffer_init(NoiseBuffer&){}
inline void noise_buffer_set_inout(NoiseBuffer&,uint8_t*,size_t,size_t){}
int noise_cipherstate_encrypt(NoiseCipherState*,NoiseBuffer*);int noise_cipherstate_decrypt(NoiseCipherState*,NoiseBuffer*);int noise_cipherstate_free(NoiseCipherState*);
namespace esphome::noise{class NoiseContext{public:void set_psk(const uint8_t*);};class NoiseResponderHandshake{public: enum class Action{ACTION_WRITE};int init(NoiseContext&,const uint8_t*,size_t);int read_message(const uint8_t*,size_t);Action action();int write_message(uint8_t*,size_t,size_t&);int split(NoiseCipherState*&,NoiseCipherState*&);};}
