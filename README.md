# arithmetic

Arithmetic is an expression-processing engine for asynchronous hardware languages.

It combines four major capabilities:

1. A symbolic intermediate representation for computations, references and declarations.
2. A type and specialization engine for resolving expressions and determining numeric encodings.
3. An expression transformation engine for simplification, substitution and rule-based optimization.
4. A simulation foundation for evaluating computations with physical state and composing concurrent assignments.

The expression graph connects all four. Value provides their shared
computational representation, Signature provides their shared type
representation, and State provides their shared execution environment.

Build an expression once and evaluate it against different circuit states.
Bok uses this C++17 library for computations, guards, assignments and type
parameters in CHP, Flow and GC. HSE and PRS use the sibling `boolean` library.

Why does a circuit need special rules for arithmetic? Consider `x * 0`.
Once data arrives on `x`, the answer is zero. While the input is neutral,
the circuit may still need to wait. Replacing the expression with a constant
can make the output arrive too early. The [design guide](docs/concepts.md)
explains how values carry both data and validity.

## Build and test

Run these commands from the library root with GNU Make and a C++17 compiler.
The Makefile expects the sibling `common` library in `../common`.

```sh
make -C ../common
make
```

This builds `libarithmetic.a`. To build and run the tests, the Makefile also
expects a Google Test checkout at `../../googletest` with the compiled library
in `build/lib`. Set `GTEST` to use another checkout.

```sh
make tests
./test
```

## Quick start

Save the following as `example.cpp`. It builds `(x + 0) * 2`, simplifies a
copy, and evaluates it with `x = 5`. Variable IDs identify slots in a
`State`, so the same expression can be reused with different inputs.

```cpp
#include <arithmetic/action.h>
#include <arithmetic/algorithm.h>
#include <cassert>

int main() {
    using namespace arithmetic;

    Expression x = Expression::varOf(0);
    Expression y = Expression::varOf(1);
    Expression expr = (x + Expression::intOf(0)) * Expression::intOf(2);
    Expression simplified = expr.minimized();

    State current(0, Value::intOf(5));
    ValRef result = evaluate(simplified, simplified.top, current);
    assert(sameData(result.val, Value::intOf(10)));

    // Evaluate y = x * 2 into a separate set of assignments.
    State assignments;
    Action(y, simplified).evaluate(assignments, current);
    assert(sameData(assignments.get(1), Value::intOf(10)));
}
```

Compile and run it from the library root.

```sh
c++ -std=c++17 -I. -I../common example.cpp -L. -L../common -larithmetic -lcommon -pthread -o example
./example
```

## Where to go next

- [Follow the example through the library](docs/architecture.md). An
  `Expression` holds the computation, a `State` supplies inputs and an
  `Action` records writes for the simulator to apply later.
- [Check a typed expression](docs/type-checker.md). The example above
  evaluates integer values directly. In a compiler, substitute parameters
  and run `checkTypes` on all live roots before simplifying. Cleanup can
  hide type errors. With a concrete integer `x`, [mixed arithmetic](docs/numeric-inference.md#mixed-arithmetic)
  uses the values of `0` and `2` to size the results.
- [Browse the guides](docs/README.md) for simulation, rewriting and host
  integration. [MIGRATION](MIGRATION) covers migration from `develop`,
  including the change from an exclusive end to a slice length.

The default rule rewrites `x * 0` to `sync(0, x)` so the zero waits for `x`. See the
[synchronized zero example](docs/concepts.md#representing-a-synchronized-zero-today)
for a value-level comparison. [BUGS](BUGS) tracks known discrepancies and [TODO](TODO)
lists remaining work. See [proposals](proposals/README.md) for open design questions.

## License

Licensed by Broccoli, LLC under GNU GPL v3.

Written by Ned Bingham.
Copyright © 2021, Broccoli, LLC.

Bok is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Bok is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

A copy of the GNU General Public License may be found in COPYRIGHT.
Otherwise, see <https://www.gnu.org/licenses/>.
