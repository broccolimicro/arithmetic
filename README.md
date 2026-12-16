# arithmetic

## Overview

`arithmetic` is a C++17 library for building, evaluating, and rewriting
symbolic expressions in asynchronous circuit specifications. Bok's
data-level languages (CHP, Flow, and GC) use the same expression model
for computations, guards, assignment destinations, and type parameters.

Bok's wire-level languages (HSE and PRS) use the sibling `boolean` library.
Both libraries model individual wires. `arithmetic` also models data
encoded across multiple wires, including integers and structured values.

## Key concepts

- **Data and validity.** A transmitted zero is valid data. A neutral
  encoding is the spacer between transmissions. The library distinguishes
  valid, neutral, unknown, and unstable signals.
- **Values as constraints.** The value lattice describes which concrete
  states are possible. Intersection combines constraints on one location.
  Wire AND models a physical gate.
- **Local and remote knowledge.** A net can have ends in several
  isochronic regions. A change at one end can leave another region
  uncertain until a guard there establishes the new value.
- **Parallel assignments and choice.** Simultaneous assignments read
  the same input state. A choice preserves alternative sets of writes
  so the simulator can select among them.
- **Synchronization.** A computation can depend on an input's arrival
  even when its result is constant. Preserving that dependency during
  rewriting is an ongoing [development goal](TODO).

Read [Design concepts](docs/concepts.md) for the intended semantics and
the physical assumptions behind them.

See [SEMANTICS](SEMANTICS) for changes since `develop`, including the
change from an exclusive end to a length in slice expressions.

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
    assert(areSame(result.val, Value::intOf(10)));

    // Evaluate y = x * 2 into a separate set of assignments.
    State assignments;
    Action(y, simplified).evaluate(assignments, current);
    assert(areSame(assignments.get(1), Value::intOf(10)));
}
```

Compile and run it from the library root.

```sh
c++ -std=c++17 -I. -I../common example.cpp -L. -L../common -larithmetic -lcommon -pthread -o example
./example
```

## Architecture

An `Expression` stores operations by index. Its root operand, `top`,
identifies the result. Evaluation reads variables from a `State` and
returns a `ValRef` containing the value and, for an addressable result,
its location.

```text
Expression ──► optional simplification ──┐
                                        ├──► evaluate() ──► ValRef
State ──────────────────────────────────┘
```

An `Action` uses the destination's location and the source's value to
record a pending write. Applying those writes to the current state is
a separate simulation step.

## Documentation

The [documentation index](docs/README.md) includes suggested reading paths.

| Subject | Guides |
| --- | --- |
| Design and organization | [Concepts](docs/concepts.md) · [Architecture](docs/architecture.md) |
| Data representation | [Values and signal states](docs/values.md) |
| Symbolic computation | [Expressions](docs/expressions.md) · [Evaluation](docs/evaluation.md) · [Rewriting](docs/rewriting.md) |
| Simulation | [States and regions](docs/state.md) · [Actions](docs/actions.md) |
| Type system | [Types and templates](docs/types.md) · [Expression type checker](docs/type-checker.md) |
| Graph internals | [Implementation details](docs/implementation-details.md) |
| Embedding the library | [Integration](docs/integration.md) |
| Contributing | [Development](docs/development.md) |

## Development status

After substitution, `checkTypes` checks supported operations, folds
constants and resolves concrete template invocations in place. Pass all
live roots together. Running `tidy` first can hide type errors or change
template arguments. See [checker coverage](docs/type-checker.md#operation-coverage)
and [build troubleshooting](docs/development.md#troubleshooting-builds).

[BUGS](BUGS) tracks discrepancies between intended and observed behavior.
[TODO](TODO) covers the type system, the planned `sync` operator, guard
handling and synchronization-preserving rewrites.

For example, the current simplifier can replace `x * 0` with a valid
zero even while `x` is neutral. See the [synchronized zero example](docs/concepts.md#representing-a-synchronized-zero-today)
for a way to retain the dependency for integer inputs.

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

