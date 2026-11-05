--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An XXH3 secret is converted as a copy, and a seed beside it is refused first
--INI--
error_reporting=-1
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Key {
    public function __construct(private string $bytes, private bool $throw = false) {}
    public function __toString(): string {
        if ($this->throw) {
            throw new RuntimeException("no key today");
        }
        return $this->bytes;
    }
}

foreach (['xxh3', 'xxh128'] as $algo) {
    echo "== $algo\n";
    // A secret that is not a string is converted for the call only: the
    // caller's array keeps what it held.
    $options = ['secret' => 1234];
    try {
        hash_init($algo, options: $options);
    } catch (Error $e) {
        echo $e->getMessage(), "\n";
    }
    var_dump($options['secret']);

    $long = ['secret' => new Key(str_repeat("\x5a", 150))];
    $a = hash($algo, "payload", options: $long);
    $b = hash($algo, "payload", options: ['secret' => str_repeat("\x5a", 150)]);
    var_dump($a === $b, $long['secret'] instanceof Key);

    // A __toString() that throws ends the call with its own exception.
    try {
        hash_init($algo, options: ['secret' => new Key('', true)]);
        echo "no exception\n";
    } catch (Throwable $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }

    // A seed beside a secret is refused before either is looked at: no
    // deprecation for the non-string secret, no conversion of it.
    try {
        hash_init($algo, options: ['seed' => 5, 'secret' => new Key('', true)]);
    } catch (Throwable $e) {
        echo get_class($e), ": ", $e->getMessage(), "\n";
    }
}
--EXPECTF--
== xxh3

Deprecated: hash_init(): Passing a secret of a type other than string is deprecated because it implicitly converts to a string, potentially hiding bugs in %s on line 18
xxh3: Secret length must be >= 136 bytes, 4 bytes passed
int(1234)

Deprecated: hash(): Passing a secret of a type other than string is deprecated because it implicitly converts to a string, potentially hiding bugs in %s on line 25
bool(true)
bool(true)

Deprecated: hash_init(): Passing a secret of a type other than string is deprecated because it implicitly converts to a string, potentially hiding bugs in %s on line 31
RuntimeException: no key today
Error: xxh3: Only one of seed or secret is to be passed for initialization
== xxh128

Deprecated: hash_init(): Passing a secret of a type other than string is deprecated because it implicitly converts to a string, potentially hiding bugs in %s on line 18
xxh128: Secret length must be >= 136 bytes, 4 bytes passed
int(1234)

Deprecated: hash(): Passing a secret of a type other than string is deprecated because it implicitly converts to a string, potentially hiding bugs in %s on line 25
bool(true)
bool(true)

Deprecated: hash_init(): Passing a secret of a type other than string is deprecated because it implicitly converts to a string, potentially hiding bugs in %s on line 31
RuntimeException: no key today
Error: xxh128: Only one of seed or secret is to be passed for initialization
