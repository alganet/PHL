--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A return in finally swallows an exception its catch threw
--FILE--
<?php
function rethrows() {
    try {
        throw new Exception("first");
    } catch (Exception $e) {
        throw $e;
    } finally {
        return "finally wins over the rethrow";
    }
}
function throwsNew() {
    try {
        throw new Exception("first");
    } catch (Exception $e) {
        throw new RuntimeException("second");
    } finally {
        return "finally wins over a new throw";
    }
}
class Svc {
    public function run() {
        try {
            throw new LogicException("in method");
        } catch (LogicException $e) {
            throw $e;
        } finally {
            return "method finally";
        }
    }
}
foreach ([fn() => rethrows(), fn() => throwsNew(), fn() => (new Svc)->run()] as $f) {
    try {
        var_dump($f());
    } catch (Throwable $e) {
        echo "escaped: ", $e->getMessage(), "\n";
    }
}
echo "the script goes on\n";
--EXPECT--
string(29) "finally wins over the rethrow"
string(29) "finally wins over a new throw"
string(14) "method finally"
the script goes on
