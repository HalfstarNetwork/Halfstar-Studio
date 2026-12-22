# Plaits engines

Synthesis engines of Mutable Instruments' Plaits, by Emilie Gillet, under the MIT license
([pichenettes/eurorack](https://github.com/pichenettes/eurorack) at `f4cfa76` and
[pichenettes/stmlib](https://github.com/pichenettes/stmlib)). "Mutable Instruments" and "Plaits"
are names of the original author's products; Halfstar Macro is not affiliated with them.

Only the engines Halfstar Macro uses are here. The sources are unmodified, except
`plaits/resources.cc`, without the FM patch banks, the speech table and an empty array
(which MSVC rejects) that those engines do not need, and `stmlib/utils/random`, whose state is one
per thread: several tracks are played at the same time.
Build with `TEST` defined: it selects the portable C++ code instead of ARM assembly.
