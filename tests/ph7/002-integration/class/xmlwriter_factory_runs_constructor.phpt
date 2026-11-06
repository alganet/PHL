--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
XMLWriter::toMemory() and toStream() run a subclass constructor
--FILE--
<?php
// The static factories build the late-static class and run its constructor,
// with no arguments, before the writer is attached; a constructor that throws
// leaves no writer behind.
class Tagged extends XMLWriter {
    public string $label;
    public function __construct() {
        $this->label = 'made by ' . static::class;
        echo "constructor ran\n";
    }
}
class Refused extends XMLWriter {
    public function __construct() {
        throw new RuntimeException('no writers today');
    }
}
$w = Tagged::toMemory();
echo get_class($w), ': ', $w->label, "\n";
$w->startElement('doc');
$w->text('body');
$w->endElement();
echo $w->outputMemory(), "\n";

$stream = fopen('php://memory', 'w+');
$s = Tagged::toStream($stream);
$s->writeElement('x', 'y');
$s->flush();
rewind($stream);
echo stream_get_contents($stream), "\n";

foreach (['toMemory' => fn() => Refused::toMemory(), 'toStream' => fn() => Refused::toStream(fopen('php://memory', 'w'))] as $how => $f) {
    try {
        $f();
    } catch (RuntimeException $e) {
        echo "$how: ", $e->getMessage(), "\n";
    }
}
var_dump(get_class(XMLWriter::toMemory()));
--EXPECT--
constructor ran
Tagged: made by Tagged
<doc>body</doc>
constructor ran
<x>y</x>
toMemory: no writers today
toStream: no writers today
string(9) "XMLWriter"
