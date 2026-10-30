--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A default of self::function or self::class before a hook list keeps the list
--FILE--
<?php
class C {
    const function = 5;
    public int $p = self::function { get => $this->p + 1; }
}
echo (new C)->p, "\n";
class D {
    const fn = 6;
    public function __construct(
        public int $p = self::fn { get => $this->p + 2; },
        public string $q = self::class { get => $this->q . "!"; },
    ) {}
}
$d = new D;
echo $d->p, " ", $d->q, "\n";
?>
--EXPECT--
6
8 D!
