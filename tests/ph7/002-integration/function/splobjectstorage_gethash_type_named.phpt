--TEST--
SplObjectStorage names the type an overridden getHash() really returned
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
foreach ([2, 1.5, null, true, [1], new stdClass] as $ret) {
    $s = new class($ret) extends SplObjectStorage {
        function __construct(private mixed $r) {}
        #[ReturnTypeWillChange]
        public function getHash($obj) { return $this->r; }
    };
    try { $s[new stdClass] = null; echo "stored\n"; }
    catch (TypeError $e) { echo preg_replace('/^.*?::/', 'C::', $e->getMessage()), "\n"; }
}
--EXPECT--
C::getHash(): Return value must be of type string, int returned
C::getHash(): Return value must be of type string, float returned
C::getHash(): Return value must be of type string, null returned
C::getHash(): Return value must be of type string, true returned
C::getHash(): Return value must be of type string, array returned
C::getHash(): Return value must be of type string, stdClass returned
