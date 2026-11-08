--TEST--
RecursiveIteratorIterator steps no further when an exhausted level's valid() re-entered it
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
class RIt implements RecursiveIterator {
    public $pos = 0;
    public $rii;
    public static bool $fired = false;
    function __construct(public array $data, public int $depth = 0) {}
    function current(): mixed { return $this->data[$this->pos] ?? null; }
    function key(): mixed { return $this->pos; }
    function next(): void { $this->pos++; }
    function rewind(): void { $this->pos = 0; }
    function valid(): bool {
        // the deepest level, once exhausted, drives the decorator from inside valid()
        if ($this->rii && $this->depth === 2 && $this->pos === count($this->data) && !self::$fired) {
            self::$fired = true;
            $this->rii->next();
        }
        return $this->pos < count($this->data);
    }
    function hasChildren(): bool { return is_array($this->current()); }
    function getChildren(): RecursiveIterator {
        $c = new RIt($this->current(), $this->depth + 1);
        $c->rii = $this->rii;
        return $c;
    }
}
foreach ([RecursiveIteratorIterator::SELF_FIRST, RecursiveIteratorIterator::LEAVES_ONLY, RecursiveIteratorIterator::CHILD_FIRST] as $mode) {
    RIt::$fired = false;
    $root = new RIt([[[1, 2], 3], 4]);
    $rii = new RecursiveIteratorIterator($root, $mode);
    $root->rii = $rii;
    $seen = [];
    foreach ($rii as $v) {
        $seen[] = is_array($v) ? 'array' : $v;
        if (count($seen) > 20) { $seen[] = '...'; break; }
    }
    echo "mode $mode: ", implode(' ', $seen), "\n";
}
--EXPECT--
mode 1: array array 1 2 3 4
mode 0: 1 2 3 4
mode 2: 1 2 array 3 array 4
