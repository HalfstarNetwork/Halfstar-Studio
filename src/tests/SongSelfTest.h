#pragma once
namespace halfstar {
int runSongSelfTest();          // --selftest-song: from a loop to a song
int runFeelSelfTest();          // the feel of a record on other notes, a part of the one above
int runVariationSelfTest();     // the same bars, a little different
int runKeyChangeSelfTest();     // a song in another key
int runIdeaSelfTest();          // a few bars in another song
int runChopSelfTest();          // a syllable that becomes an instrument
int runChoirSelfTest();         // a voice that sings along with itself
int runMoveSelfTest();          // a filter that opens, a fade, an echo on the last word
int runEarSelfTest();           // the form of a finished song
int runTransitionSelfTest();    // what leads to the next part, another one
}
