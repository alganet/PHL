--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A throw from a finally discards the return it was running for
--FILE--
<?php
function unwinding() {
    try {
        throw new Exception("first");
    } finally {
        try {
            try {
            } finally {
                return "inner";
            }
        } finally {
            throw new Exception("second");
        }
    }
}

function drained() {
    try {
        throw new Exception("third");
    } finally {
        try {
            return "drained";
        } finally {
            throw new Exception("fourth");
        }
    }
}

function fromCatch() {
    try {
        throw new Exception("caught");
    } catch (Exception $e) {
        try {
            return "from catch";
        } finally {
            throw new Exception("fifth");
        }
    }
}

function kept() {
    try {
        throw new Exception("lost");
    } finally {
        try {
            return "kept";
        } finally {
            echo "plain finally\n";
        }
    }
}

foreach (['unwinding', 'drained', 'fromCatch', 'kept'] as $name) {
    try {
        var_dump($name());
    } catch (Exception $e) {
        $previous = $e->getPrevious();
        echo "$name: ", $e->getMessage(), $previous ? " after " . $previous->getMessage() : "", "\n";
    }
}
--EXPECT--
unwinding: second after first
drained: fourth after third
fromCatch: fifth
plain finally
string(4) "kept"
