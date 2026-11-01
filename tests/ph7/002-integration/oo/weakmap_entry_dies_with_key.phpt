--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A WeakMap entry and its value are released when the key is
--FILE--
<?php
class Payload {
    public function __construct(public string $name) {}
    public function __destruct() { echo "released {$this->name}\n"; }
}

$map = new WeakMap();
$key = new stdClass();
$map[$key] = new Payload("plain");
echo "before unset\n";
unset($key);
echo "after unset: ", count($map), "\n";

$first = new WeakMap();
$second = new WeakMap();
$shared = new stdClass();
$first[$shared] = new Payload("first");
$second[$shared] = new Payload("second");
$copy = clone $first;
unset($shared);
echo "after shared key: ", count($first), count($second), count($copy), "\n";

$key = new stdClass();
$probe = WeakReference::create($key);
$map[$key] = new class($probe) {
    public function __construct(private WeakReference $probe) {}
    public function __destruct() { var_dump($this->probe->get()); }
};
unset($key);
echo "done\n";
--EXPECT--
before unset
released plain
after unset: 0
released second
released first
after shared key: 000
NULL
done
