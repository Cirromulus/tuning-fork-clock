#include "csvlogger.hpp"

void
CSVLogger::addDataPoint(Clock::LogPoint const& s)
{
    // I would like to make that more generic. Enum -> Type & member translation with templates?


    // printf("\n");

    // printf("\t@cycles     : %u.%d\n",
    //         s.fork.pllSignal.numCycles,
    //         s.fork.pllSignal.phase
    //     );
    // printf("\tdelta cycles: %u.%d\n",
    //         s.fork.fork_counts_delta,
    //         s.fork.fork_phase_delta
    //     );
    // printf("\tdelta_t     : %lld counts\n", s.fork.deltaT.count());
    // printf("\tdelta_t     : %fs\n", std::chrono::duration<double>(s.fork.deltaT));
    // printf("\tfrequency   : %fHz\n", s.fork.pllSignal.frequencyHz);
    // printf("\tlocked      : %s\n", s.fork.pllState.isLocked() ? "true" : "false");

    if (mConfig.period)
    {
        add(s.fork.fork_counts_delta);
        add(s.fork.fork_phase_delta);
        add(s.fork.deltaT.count());
    }
    if (mConfig.timestamps)
    {
        add(s.time.internalReferenceTimestamp_us);
        add(s.time.externalReferenceTimestamp_us);
    }
    if (mConfig.bmeData)
    {
        add(s.env.temperature_centidegree);
        add(s.env.pressure_q23_8);
        add(s.env.humidity_q22_10);
    }
    if (mConfig.estimations)
    {
        add(s.estimatedCorrectedDuration_us);
        add(s.time.estimatedTimeSinceBoot_us);
    }
    if (mConfig.humanReadables)
    {
        add(s.fork.getFrequency_Hz());
        add(s.env.getTemperatureDegree());
        add(s.env.getPressurePa());
        add(s.env.getHumidityPercentRH());
    }
    if (mConfig.differenceToInternal)
    {
        add(s.time.driftSinceLastUpdate_us);
    }
    if (mConfig.pllState)
    {
        add(s.fork.pllState.inputOffset);
        add(s.fork.pllState.inputNormalizer.filteredRms);
        add(s.fork.pllState.inputNormalizer.filteredGain);
        add(s.fork.pllState.integrator);
        add(s.fork.pllState.filteredPhaseDetector);
        add(s.fork.pllState.lockness);
    }

    endline();

    if (mCurrentLine % mConfig.headerEveryNumLines == 0)
    {
        emitHeader();
    }
    mCurrentLine++;
}

void
CSVLogger::emitHeader()
{
    if (mConfig.period)
    {
        add("Fork Full Cycles [count]");
        add("Fork phase [rad]");
        add("DeltaT (internal) [count]");
    }
    if (mConfig.timestamps)
    {
        add("Timestamp (internal) [count]");
        add("Timestamp (external) [count]");
    }
    if (mConfig.bmeData)
    {
        add("Temperature [0.01 DegC]");
        add("Pressure [2^(-8) Pa]");
        add("Humidity [2^(-10) %RH]");

    }
    if (mConfig.estimations)
    {
        add("Estimated DeltaT [us]");
        add("Estimated elapsed time [us]");
    }
    if (mConfig.humanReadables)
    {
        add("Current Frequency [Hz]");
        add("Temperature [DegC]");
        add("Pressure [Pa]");
        add("Humidity [%RH]");

    }
    if (mConfig.differenceToInternal)
    {
        add("Difference to internal time [us]");
    }
    if (mConfig.pllState)
    {
        add("Pll Input Offset [ADC count]");
        add("Normalizer RMS");
        add("Normalizer Gain");
        add("Integrator [Hz]");
        add("Phase Detector [?]");
        add("Lockness [??]");
    }

    endline();
}