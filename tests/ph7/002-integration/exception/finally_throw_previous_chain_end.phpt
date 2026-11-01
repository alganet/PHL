--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A throw out of a finally takes the exception it supersedes at the end of its chain
--FILE--
<?php
function chain(Throwable $e) {
    $names = [];
    for ($depth = 0; $e && $depth < 6; $depth++, $e = $e->getPrevious()) {
        $names[] = $e->getMessage();
    }
    return implode(' > ', $names) . ($e ? ' > ...' : '');
}

// the finally throws the exception the pending one already wraps: no loop
try {
    $inner = new Exception('inner');
    try {
        throw new Exception('outer', 0, $inner);
    } finally {
        throw $inner;
    }
} catch (Exception $e) {
    echo chain($e), "\n";
}

// a new exception sharing the pending one's previous: the pending one is dropped
try {
    $root = new Exception('root');
    try {
        throw new Exception('pending', 0, $root);
    } finally {
        throw new Exception('fresh', 0, $root);
    }
} catch (Exception $e) {
    echo chain($e), "\n";
}

// an explicit previous is kept, and the pending one goes below it
try {
    try {
        throw new Exception('pending');
    } finally {
        throw new Exception('fresh', 0, new Exception('given'));
    }
} catch (Exception $e) {
    echo chain($e), "\n";
}
?>
--EXPECT--
inner
fresh > root
fresh > given > pending
