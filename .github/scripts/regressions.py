"""Run both Google Test binaries and compare named outcomes."""
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path


def results(report, status):
    root = ET.parse(report).getroot()
    outcomes = {}
    for case in root.findall("testsuite/testcase"):
        name = case.attrib["classname"] + "." + case.attrib["name"]
        if name in outcomes:
            raise ValueError(f"Duplicate test {name}")
        if case.find("failure") is not None:
            outcomes[name] = "failed"
        elif case.get("status") != "run" or case.get("result") != "completed":
            outcomes[name] = "skipped"
        else:
            outcomes[name] = "passed"

    failures = list(outcomes.values()).count("failed")
    if (root.tag != "testsuites" or not outcomes or int(root.attrib["errors"])
            or len(outcomes) != int(root.attrib["tests"])
            or failures != int(root.attrib["failures"])
            or status != int(failures > 0)):
        raise ValueError(f"Incomplete or inconsistent test run (exit {status})")
    return outcomes


def run(directory):
    with tempfile.TemporaryDirectory() as tmp:
        report = Path(tmp) / "tests.xml"
        process = subprocess.run(["./test", f"--gtest_output=xml:{report}"], cwd=directory)
        return results(report, process.returncode)


# Test migrations between develop and feature/typecheck. Retire after the first merge.
SUCCESSORS = {
    "ArithmeticType.ConvertsConcreteSignatureToTemplate":
        "ArithmeticType.ResolvesConstantSignatureWithMixedArguments",
    "ArithmeticType.EvaluatesSignatureParametersAndBoundsSeparately":
        "ArithmeticRegistry.EvaluatesSignatureParametersAndBoundsSeparately",
    "ArithmeticType.EvaluatesTypeParametersAndMembers":
        "BooleanTyping.EvaluatesTypeParametersAndMembers",
    "ArithmeticType.RejectsNonvalidAndUnrepresentableArrayBounds":
        "ArithmeticType.RejectsInvalidArrayBoundsWithoutPartialSignatures",
    "ArithmeticType.ReportsNonIntegerArrayBound":
        "ArithmeticType.RejectsInvalidArrayBoundsWithoutPartialSignatures",
    "Expression.IntegerSlicesUseBothBounds": "Expression.IntegerSlicesUseStartAndLength",
}


def compare(base, candidate):
    regressions = []
    for name, previous in sorted(base.items()):
        target = name
        if name not in candidate and name in SUCCESSORS and SUCCESSORS[name] not in base:
            target = SUCCESSORS[name]
            print("Checking", name, "as", target)
        current = candidate.get(target, "missing")
        if current != previous and current != "passed" and previous != "skipped":
            regressions.append(f"{name} ({previous} -> {current})")
    for name, outcome in sorted(candidate.items()):
        if outcome != "passed":
            print("Existing" if name in base else "New", outcome, name)
    for change in regressions:
        print("Regression:", change)
    print(f"{len(base)} baseline tests, {len(candidate)} candidate tests, "
          f"{len(regressions)} regressions")
    return regressions


if __name__ == "__main__":
    sys.exit(bool(compare(run(sys.argv[1]), run(sys.argv[2]))))
