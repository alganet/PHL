--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A WeakMap entry is collected with its key or with its map, whichever dies
--FILE--
<?php
class Token {
    public $link;
    public function __construct(public string $name) {}
    public function __destruct() { echo "released {$this->name}\n"; }
}

$registry = new WeakMap();

$self = new Token("self");
$registry[$self] = $self;
$self = null;
$count = gc_collect_cycles();
echo "collected: $count\n";
var_dump(count($registry));

$key = new Token("key");
$holder = new Token("holder");
$holder->link = $key;
$registry[$key] = $holder;
$key = $holder = null;
gc_collect_cycles();
var_dump(count($registry));

$kept = new Token("kept");
$registry[$kept] = ["back" => $kept];
gc_collect_cycles();
var_dump(count($registry), $registry[$kept]["back"]->name);

$other = new WeakMap();
$shared = new Token("shared");
$registry[$shared] = $shared;
$other[$shared] = $shared;
$shared = null;
gc_collect_cycles();
var_dump(count($registry), count($other));
$owner = new Token("owner");
$cyclic = new WeakMap();
$cyclic[$owner] = [$owner, $cyclic];
$watch = WeakReference::create($cyclic);
$cyclic = null;
gc_collect_cycles();
var_dump($watch->get() === null, $owner->name);
echo "done\n";
--EXPECT--
released self
collected: 1
int(0)
released key
released holder
int(0)
int(1)
string(4) "kept"
released shared
int(1)
int(0)
bool(true)
string(5) "owner"
done
released owner
released kept
