#ifndef BIQUAD_FILTER_HPP
#define BIQUAD_FILTER_HPP

namespace ffb {

class BiquadFilter {
public:
  void  configureLowPass(float cutoff_hz, float sample_rate_hz,
                         float q = 0.70710678f);
  float process(float input);
  void  reset(float initial_value = 0.0f);
  bool  isConfigured() const { return configured_; }

private:
  float b0_         = 1.0f;
  float b1_         = 0.0f;
  float b2_         = 0.0f;
  float a1_         = 0.0f;
  float a2_         = 0.0f;
  float z1_         = 0.0f;
  float z2_         = 0.0f;
  bool  configured_ = false;
};

} // namespace ffb

#endif /* BIQUAD_FILTER_HPP */
