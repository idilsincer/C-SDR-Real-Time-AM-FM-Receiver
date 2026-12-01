#pragma once

/// Umbrella header for the sdr_core library.
///
/// Includes the public DSP and source interfaces. The audio output and
/// RTL-SDR backends are separate optional targets (sdr_audio, sdr_rtlsdr)
/// with their own headers under sdr/audio/ and sdr/sources/.

#include "sdr/core/SourceConfig.hpp"
#include "sdr/core/Types.hpp"

#include "sdr/dsp/AudioProcessor.hpp"
#include "sdr/dsp/Decimator.hpp"
#include "sdr/dsp/Demodulator.hpp"
#include "sdr/dsp/FirFilter.hpp"
#include "sdr/dsp/FrequencyShifter.hpp"
#include "sdr/dsp/SignalProcessor.hpp"
#include "sdr/dsp/SpectrumAnalyzer.hpp"

#include "sdr/sources/ISdrSource.hpp"
#include "sdr/sources/SyntheticSignalSource.hpp"
