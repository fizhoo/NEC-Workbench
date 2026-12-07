Outputs for the output parser's tests in tests/CoreTests.cpp: each .nec deck run by the
bundled nec2c 1.3.3 (<name>.nec2c.out) and OpenNEC 2.5.0 at 9bacb4c (<name>.onec.out), as
packaging/engines/*/engine runs them, line endings made LF. The decks solve one frequency
more than once, with and without a model change between, probe currents with PT, and sweep.
tag0-feed and tag0-reprint feed a wire on tag 0, whose source (tag 0, seg 4) has the same
numbers as the current at absolute segment 4.
pt-off-ex-moved and pt-off-reprint print no currents (PT -1; OpenNEC ignores PT and prints
them): the source moves from segment 4 to 3 at one frequency, or the deck is printed again.
