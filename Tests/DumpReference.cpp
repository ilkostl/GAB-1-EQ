// Writes the reference scenario's audio to a raw float file. Built once against GAB-1 EQ 1.4
// and once against GAB-2 EQ so the two files can be compared byte for byte.
#include "ReferenceScenario.h"
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) return 2;
    Gab1Processor p;
    const auto out = renderReferenceScenario (p);
    juce::File (argv[1]).replaceWithData (out.data(), out.size() * sizeof (float));
    std::printf ("wrote %zu samples\n", out.size());
    return 0;
}
