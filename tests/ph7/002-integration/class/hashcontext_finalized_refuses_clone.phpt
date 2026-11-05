--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A finalized HashContext refuses clone
--FILE--
<?php
// A live context clones into an independent copy.
$ctx = hash_init('sha256');
hash_update($ctx, 'first half, ');
$copy = clone $ctx;
hash_update($copy, 'second half');
echo hash_final($copy) === hash('sha256', 'first half, second half') ? "copy carries on\n" : "copy lost\n";
echo hash_final($ctx) === hash('sha256', 'first half, ') ? "original untouched\n" : "original changed\n";

// Once hash_final() has taken the digest there is nothing left to copy:
// both spellings of clone refuse with php's ValueError.
foreach (['clone $ctx' => fn($c) => clone $c, 'clone($ctx)' => fn($c) => clone($c)] as $how => $f) {
    try {
        $f($ctx);
        echo "$how: cloned\n";
    } catch (ValueError $e) {
        echo "$how: ", $e->getMessage(), "\n";
    }
}
var_dump((new ReflectionClass(HashContext::class))->isCloneable());

$hmac = hash_init('sha1', HASH_HMAC, 'secret');
hash_update($hmac, 'message');
$twin = clone $hmac;
var_dump(hash_final($twin) === hash_hmac('sha1', 'message', 'secret'));
hash_final($hmac);
try {
    clone $hmac;
} catch (ValueError $e) {
    echo $e->getMessage(), "\n";
}
--EXPECT--
copy carries on
original untouched
clone $ctx: Cannot clone a finalized HashContext
clone($ctx): Cannot clone a finalized HashContext
bool(true)
bool(true)
Cannot clone a finalized HashContext
