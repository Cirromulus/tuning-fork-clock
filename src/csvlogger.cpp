#include "csvlogger.hpp"

void
CSVLogger::addDataPoint(Clock::LogPoint const& s)
{
    // I would like to make that more generic. Enum -> Type & member translation with templates?


    printf("\n");

    printf("\t@cycles     : %u.%d\n",
            s.fork.pllSignal.numCycles,
            s.fork.pllSignal.phase
        );
    printf("\tdelta cycles: %u.%d\n",
            s.fork.fork_counts_delta,
            s.fork.fork_phase_delta
        );
    printf("\tdelta_t     : %lld counts\n", s.fork.deltaT.count());
    printf("\tdelta_t     : %fs\n", std::chrono::duration<double>(s.fork.deltaT));
    printf("\tfrequency   : %fHz\n", s.fork.pllSignal.frequencyHz);
    printf("\tlocked      : %s\n", s.fork.pllState.isLocked() ? "true" : "false");

    // FIXME: Somehow crashes the System?!
    // Probably something with the Serial abstraction

    // printf("Add data point");
    // printf("period");
    // if (mConfig.period)
    // {
    //     mSerial.print("%lld", s.fork.fork_counts_delta);
    //     mSerial.print("%f", s.fork.fork_phase_delta);
    //     mSerial.print("%lld", s.fork.deltaT.count());
    // }
    // printf("timestamps");
    // if (mConfig.timestamps)
    // {
    //     mSerial.print(",%llu", s.time.internalReferenceTimestamp_us);
    //     mSerial.print(",%llu", s.time.externalReferenceTimestamp_us);
    // }
    // printf("bmeData");
    // if (mConfig.bmeData)
    // {
    //     mSerial.print(",%lld,%llu,%llu",
    //         s.env.temperature_centidegree,
    //         s.env.pressure_q23_8,
    //         s.env.humidity_q22_10
    //     );
    // }
    // printf("estimations");
    // if (mConfig.estimations)
    // {
    //     mSerial.print(",%lu,%llu",
    //             s.estimatedCorrectedDuration_us,
    //             s.time.estimatedTimeSinceBoot_us
    //     );
    // }
    // printf("humanReadables");
    // if (mConfig.humanReadables)
    // {
    //     mSerial.print(",%f,%ld,%lu,%lu",
    //             s.fork.getFrequency_Hz(),
    //             s.env.getTemperatureDegree(),
    //             s.env.getPressurePa(),
    //             s.env.getHumidityPercentRH());
    // }
    // printf("diffToInternal");
    // if (mConfig.differenceToInternal)
    // {
    //     mSerial.print(",%lld", s.time.driftSinceLastUpdate_us);
    // }
    // printf("pllState");
    // if (mConfig.pllState)
    // {
    //     mSerial.print(",%f,%f,%f,%f,%f,%f",
    //         s.fork.pllState.inputOffset,
    //         s.fork.pllState.inputNormalizer.filteredRms,
    //         s.fork.pllState.inputNormalizer.filteredGain,
    //         s.fork.pllState.integrator,
    //         s.fork.pllState.filteredPhaseDetector,
    //         s.fork.pllState.lockness
    //     );
    // }

    // printf("endline");
    // mSerial.print ("\r\n");

    // if (mCurrentLine % mConfig.headerEveryNumLines == 0)
    // {
    //     printf("header");
    //     emitHeader();
    // }
    mCurrentLine++;
}

void
CSVLogger::emitHeader()
{
    if (mConfig.period)
    {
        mSerial.print ("Fork Full Cycles [count], ");
        mSerial.print ("Fork phase [rad], ");
        mSerial.print ("DeltaT (internal) [count], ");
    }
    if (mConfig.timestamps)
    {
        mSerial.print ("Timestamp (internal) [count], ");
        mSerial.print ("Timestamp (external) [count], ");
    }
    if (mConfig.bmeData)
    {
        mSerial.print ("Temperature [0.01 DegC], ");
        mSerial.print ("Pressure [2^(-8) Pa], ");
        mSerial.print ("Humidity [2^(-10) %RH], ");

    }
    if (mConfig.estimations)
    {
        mSerial.print (", Estimated DeltaT [us]");
        mSerial.print (", Estimated elapsed time [us]");
    }
    if (mConfig.humanReadables)
    {
        mSerial.print (", Current Frequency [Hz]");
        mSerial.print (", Temperature [DegC]");
        mSerial.print (", Pressure [Pa]");
        mSerial.print (", Humidity [%RH]");

    }
    if (mConfig.differenceToInternal)
    {
        mSerial.print (", Difference to internal time [us]");
    }
    if (mConfig.pllState)
    {
        mSerial.print (", Pll Input Offset [ADC count]");
        mSerial.print (", Normalizer RMS");
        mSerial.print (", Normalizer Gain");
        mSerial.print (", Integrator [Hz]");
        mSerial.print (", Phase Detector [?]");
        mSerial.print (", Lockness [??]");
    }
    mSerial.print ("\r\n");
}