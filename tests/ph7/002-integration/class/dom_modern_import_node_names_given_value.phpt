--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\Document::importNode() names a refused boolean by its value
--FILE--
<?php
class N {}
$m = Dom\XMLDocument::createFromString('<r/>');
foreach ([true, false, null, 1, 1.5, "s", [], new N, STDIN] as $v) { try { $m->importNode($v); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
$h = Dom\HTMLDocument::createEmpty();
try { $h->importNode(false); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { $h->importNode(new DOMText("x")); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
--EXPECT--
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, true given
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, false given
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, null given
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, int given
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, float given
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, string given
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, array given
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, N given
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, resource given
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, false given
TypeError: Dom\Document::importNode(): Argument #1 ($node) must be of type Dom\Node, DOMText given
