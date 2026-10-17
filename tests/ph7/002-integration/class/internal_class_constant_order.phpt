--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An internal subclass lists its inherited constants before its own
--DESCRIPTION--
php registers an internal class against its parent and only then declares
its constants, so getConstants() and the export list the inherited ones
first -- RecursiveArrayIterator's CHILD_ARRAYS_ONLY after ArrayIterator's
two -- where a user class lists its own first. Pdo\Sqlite's own constants
come in php's declaration order. Here internal subclasses listed their own
first, and Pdo\Sqlite's own in another order.
--SKIPIF--
<?php
if (!class_exists('Phar') || !class_exists('Pdo\\Sqlite')) { echo 'skip needs phar and pdo_sqlite'; }
?>
--FILE--
<?php
foreach (['RecursiveArrayIterator', 'RecursiveTreeIterator', 'Phar'] as $c) {
    echo $c, ': ', implode(' ', array_keys((new ReflectionClass($c))->getConstants())), "\n";
}
$r = new ReflectionClass('Pdo\Sqlite');
$k = $r->getReflectionConstants();
echo 'Pdo\Sqlite first: ', $k[0]->name, '@', $k[0]->getDeclaringClass()->name, "\n";
echo 'Pdo\Sqlite own: ', implode(' ', array_map(fn($c) => $c->name, array_filter($k, fn($c) => $c->getDeclaringClass()->name === 'Pdo\Sqlite'))), "\n";
class A { const X = 1; } class B extends A { const Y = 2; }
echo 'B: ', implode(' ', array_keys((new ReflectionClass('B'))->getConstants())), "\n";
--EXPECT--
RecursiveArrayIterator: STD_PROP_LIST ARRAY_AS_PROPS CHILD_ARRAYS_ONLY
RecursiveTreeIterator: LEAVES_ONLY SELF_FIRST CHILD_FIRST CATCH_GET_CHILD BYPASS_CURRENT BYPASS_KEY PREFIX_LEFT PREFIX_MID_HAS_NEXT PREFIX_MID_LAST PREFIX_END_HAS_NEXT PREFIX_END_LAST PREFIX_RIGHT
Phar: CURRENT_MODE_MASK CURRENT_AS_PATHNAME CURRENT_AS_FILEINFO CURRENT_AS_SELF KEY_MODE_MASK KEY_AS_PATHNAME FOLLOW_SYMLINKS KEY_AS_FILENAME NEW_CURRENT_AND_KEY OTHER_MODE_MASK SKIP_DOTS UNIX_PATHS BZ2 GZ NONE PHAR TAR ZIP COMPRESSED PHP PHPS MD5 OPENSSL OPENSSL_SHA256 OPENSSL_SHA512 SHA1 SHA256 SHA512
Pdo\Sqlite first: PARAM_NULL@PDO
Pdo\Sqlite own: DETERMINISTIC OPEN_READONLY OPEN_READWRITE OPEN_CREATE ATTR_OPEN_FLAGS ATTR_READONLY_STATEMENT ATTR_EXTENDED_RESULT_CODES ATTR_BUSY_STATEMENT ATTR_EXPLAIN_STATEMENT ATTR_TRANSACTION_MODE TRANSACTION_MODE_DEFERRED TRANSACTION_MODE_IMMEDIATE TRANSACTION_MODE_EXCLUSIVE EXPLAIN_MODE_PREPARED EXPLAIN_MODE_EXPLAIN EXPLAIN_MODE_EXPLAIN_QUERY_PLAN OK DENY IGNORE
B: Y X
