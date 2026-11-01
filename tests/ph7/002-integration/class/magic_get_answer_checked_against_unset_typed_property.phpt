--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
What __get answers for a typed property unset() emptied is held to that type
--FILE--
<?php
class Holder {
    public int $count;
    public ?string $label;
    public DateTimeInterface $when;
    public function __get($name) {
        echo "__get($name)\n";
        return match ($name) {
            'count' => '41',
            'label' => 99,
            'when' => new stdClass,
        };
    }
}

$h = new Holder;
unset($h->count, $h->label, $h->when);

$read = $h->count;
var_dump($read);
var_dump($h->label);
var_dump($h->count ?? 'fallback');
try {
    var_dump($h->when);
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
var_dump(isset($h->count));

class Nothing {
    public int $value;
    public function __get($name) { }
}
$n = new Nothing;
unset($n->value);
try {
    $n->value;
} catch (TypeError $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
__get(count)
int(41)
__get(label)
string(2) "99"
__get(count)
int(41)
__get(when)
Value of type stdClass returned from Holder::__get() must be compatible with unset property Holder::$when of type DateTimeInterface
bool(false)
Value of type null returned from Nothing::__get() must be compatible with unset property Nothing::$value of type int
