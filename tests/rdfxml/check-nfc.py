"""Check RDF/XML NFC diagnostics, literal preservation, and acceptance through rapper."""

import subprocess
import sys
from pathlib import Path


def main():
    rapper, nfc_mode, fixture_dir, *fixtures = sys.argv[1:]
    icu_enabled = nfc_mode == "icu"
    failures = 0
    for fixture in fixtures:
        path = Path(fixture_dir) / fixture
        decomposed = path.read_bytes()
        # U+0308 can compose with u, but not with q. The q sequence is
        # normalized even though ICU's quick check can return MAYBE.
        normalized = decomposed.replace("u\u0308".encode(), "q\u0308".encode())
        for label, rdf, expected_literal in (
            ("decomposed", decomposed, b'"u\\u0308"'),
            ("normalized", normalized, b'"q\\u0308"'),
        ):
            for fatal in (False, True):
                for ignore_errors in (False, True) if fatal else (False,):
                    cmd = [rapper, "-q"]
                    if ignore_errors:
                        cmd.append("-e")
                    cmd.extend([
                        "-i", "rdfxml", "-o", "ntriples",
                        "-f", f"nonNFCfatal={int(fatal)}", "-",
                        "http://example.org/base",
                    ])
                    result = subprocess.run(
                        cmd,
                        input=rdf,
                        stdout=subprocess.PIPE,
                        stderr=subprocess.PIPE,
                    )
                    diagnostic = icu_enabled and label == "decomposed"
                    expect_fail = diagnostic and fatal
                    expected_status = (1 if fatal else 2) if diagnostic else 0
                    severity = b"Error" if fatal else b"Warning"
                    lines = result.stdout.splitlines()
                    expect_stderr_diag = diagnostic and not ignore_errors
                    reasons = []
                    if result.returncode != expected_status:
                        reasons.append(
                            f"expected status {expected_status}, got {result.returncode}"
                        )
                    has_diag = b"not in Unicode Normal Form C" in result.stderr
                    if has_diag != expect_stderr_diag:
                        reasons.append(
                            f"expected NFC diagnostic={expect_stderr_diag}, got {has_diag}"
                        )
                    elif expect_stderr_diag and severity + b" - " not in result.stderr:
                        reasons.append(f"missing {severity.decode()} diagnostic prefix")
                    if expect_fail:
                        if lines:
                            reasons.append(f"expected no triples, got {len(lines)}")
                    elif (
                        len(lines) != 1
                        or b"/ns/blah>" not in lines[0]
                        or expected_literal not in lines[0]
                    ):
                        reasons.append(
                            f"expected 1 triple with {expected_literal!r}, got {len(lines)}"
                        )
                    if reasons:
                        print(
                            f"{path.name}, {label}, nonNFCfatal={int(fatal)}, "
                            f"ignore_errors={int(ignore_errors)}: "
                            + "; ".join(reasons)
                            + f"\nstdout: {result.stdout!r}\nstderr: {result.stderr!r}",
                            file=sys.stderr,
                        )
                        failures += 1
    return int(bool(failures))


if __name__ == "__main__":
    sys.exit(main())
