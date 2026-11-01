--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
#[\Override] accepts implementing a used trait's abstract method
--FILE--
<?php
trait T { abstract public function t(): void; public function c(): void {} }
trait U { use T; }
class C { use T; #[\Override] public function t(): void {} }
class D { use U; #[\Override] public function t(): void {} }
echo "ok\n";

--EXPECT--
ok
