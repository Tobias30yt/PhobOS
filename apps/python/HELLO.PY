"""Run in the PhobOS shell: python HELLO.PY"""

import json
import sys

demo_answer = sum(range(7)) * 2
assert demo_answer == 42
assert __name__ == "__main__"
assert sys.argv[0] == "HELLO.PY"
print("Hello from native CPython on PhobOS!")
print(json.dumps({"answer": demo_answer, "python": sys.version.split()[0]}))
print("PHOBOS_FILE_TEST_PASS")
