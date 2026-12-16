# Arithmetic documentation

Start with the [quick start](../README.md#quick-start) to compile a small
program, or read the [architecture guide](architecture.md) to follow an
expression from construction to assignment.

See [SEMANTICS](../SEMANTICS) for migration examples and changes since `develop`.

## Guides

| Guide | Questions it answers |
| --- | --- |
| [Design concepts](concepts.md) | How do signal states, isochronic regions, and guards model a circuit? |
| [Architecture](architecture.md) | How do the modules fit together? Which components does the host supply? |
| [Implementation details](implementation-details.md) | Where do IDs live and how do call and cast operands change during checking? |
| [Values and signal states](values.md) | How do validity, truth, neutrality, instability, and uncertainty interact? |
| [Expressions](expressions.md) | How do I build a graph, share computations, and substitute parameters? |
| [Evaluation](evaluation.md) | How are inputs resolved? When does a result carry a writable reference? |
| [States and regions](state.md) | How do partial writes, masks, interference, and alternatives work? |
| [Actions](actions.md) | How do I express simultaneous updates, inspect guards, and select an alternative? |
| [Rewriting](rewriting.md) | How do I simplify an expression, write rules, and control termination? |
| [Types and templates](types.md) | How do parameters and bounds become a resolved signature? |
| [Contextual inference proposal](contextual-inference.md) | How do expected types reach constants inside shared expressions? |
| [Expression type checker](type-checker.md) | How does checking resolve a graph and return root signatures? |
| [TypeSet proposal](typeset-proposal.md) | How should the host resolve overloaded calls and return multiple outputs? |
| [Integration](integration.md) | How do I connect host storage, functions, symbols, and optimizers? |
| [Development](development.md) | How do I build, test, debug, and extend the implementation? |

## Reading paths

- **Evaluate a formula.** [Build the expression](expressions.md#build-and-reuse-an-expression),
  [trace its evaluation](evaluation.md#follow-a-runtime-evaluation), then
  [interpret the result](evaluation.md#interpret-a-result).
- **Simulate a transition.** Start with [signal states](values.md#validity-and-truthiness),
  inspect [guards and alternatives](actions.md#guards-and-selection), then
  [apply the writes](state.md#stability-and-visibility).
- **Optimize a graph.** Review [operation indices](expressions.md#read-the-graph),
  [apply one match](rewriting.md#find-and-apply-one-match), then
  [check the input domain](rewriting.md#check-a-rule-against-its-input-domain).
- **Embed the library.** Check [interface lifetimes](integration.md#build-and-ownership),
  [implement a registry](types.md#provide-a-typeset), and
  [supply function calls](integration.md#execute-a-host-function).
- **Change the implementation.** Read the [component map](architecture.md#component-map)
  and [development guide](development.md). Check the
  [build troubleshooting guide](development.md#troubleshooting-builds) before diagnosing a failing test.
