"""Normalize the installed Czech MSVC output for Ninja's ASCII include scanner.

VSLANG=1033 is insufficient when only Czech compiler resources are installed.
The compiler emits CP1250 even with a UTF8 console; CMake's detected prefix was
misdecoded as OEM, silently recording zero header dependencies. This launcher
normalizes both the include prefix and path encoding without changing arguments.
"""
import subprocess
import sys

CZECH_PREFIX = 'Poznámka: Včetně souboru: '
ENGLISH_PREFIX = 'Note: including file: '


def normalize(line):
    try:
        decoded = line.decode('utf-8')
    except UnicodeDecodeError:
        decoded = line.decode('cp1250')
    if decoded.startswith(CZECH_PREFIX):
        decoded = ENGLISH_PREFIX + decoded[len(CZECH_PREFIX):]
    return decoded.encode('utf-8')


def main():
    if len(sys.argv) < 2:
        raise SystemExit('Expected compiler executable and arguments.')
    # MSVC diagnostic/include output can use either stream. Merge them in the
    # original emission order and let Ninja parse the normalized combined stream.
    process = subprocess.Popen(sys.argv[1:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    for line in iter(process.stdout.readline, b''):
        sys.stdout.buffer.write(normalize(line))
        sys.stdout.buffer.flush()
    process.stdout.close()
    return process.wait()


if __name__ == '__main__':
    sys.exit(main())
