--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A namespaced DOM collection refuses a ?? or ??= offset type in the isset-or-empty wording
--FILE--
<?php
$d = Dom\XMLDocument::createFromString('<r class="A B"><a/></r>');
$targets = ['Dom\TokenList' => $d->documentElement->classList, 'Dom\NodeList' => $d->documentElement->childNodes, 'Dom\HTMLCollection' => $d->documentElement->children, 'Dom\NamedNodeMap' => $d->documentElement->attributes];
foreach ($targets as $name => $t) {
  foreach ([null, [], new stdClass, 1.0] as $k) {
    try { $v = $t[$k] ?? 'dflt'; echo "$name ?? ", is_object($v) ? get_class($v) : var_export($v, true), "\n"; } catch (Throwable $e) { echo "$name ??: ", $e->getMessage(), "\n"; }
    try { $t[$k] ??= 'x'; echo "$name ??= done\n"; } catch (Throwable $e) { echo "$name ??=: ", $e->getMessage(), "\n"; }
  }
}
--EXPECT--
Dom\TokenList ??: Cannot access offset of type null in isset or empty
Dom\TokenList ??=: Cannot access offset of type null in isset or empty
Dom\TokenList ??: Cannot access offset of type array in isset or empty
Dom\TokenList ??=: Cannot access offset of type array in isset or empty
Dom\TokenList ??: Cannot access offset of type stdClass in isset or empty
Dom\TokenList ??=: Cannot access offset of type stdClass in isset or empty
Dom\TokenList ?? 'B'
Dom\TokenList ??= done
Dom\NodeList ??: Cannot access offset of type null in isset or empty
Dom\NodeList ??=: Cannot access offset of type null in isset or empty
Dom\NodeList ??: Cannot access offset of type array in isset or empty
Dom\NodeList ??=: Cannot access offset of type array in isset or empty
Dom\NodeList ??: Cannot access offset of type stdClass in isset or empty
Dom\NodeList ??=: Cannot access offset of type stdClass in isset or empty
Dom\NodeList ?? 'dflt'
Dom\NodeList ??=: Cannot use object of type Dom\NodeList as array
Dom\HTMLCollection ??: Cannot access offset of type null in isset or empty
Dom\HTMLCollection ??=: Cannot access offset of type null in isset or empty
Dom\HTMLCollection ??: Cannot access offset of type array in isset or empty
Dom\HTMLCollection ??=: Cannot access offset of type array in isset or empty
Dom\HTMLCollection ??: Cannot access offset of type stdClass in isset or empty
Dom\HTMLCollection ??=: Cannot access offset of type stdClass in isset or empty
Dom\HTMLCollection ?? 'dflt'
Dom\HTMLCollection ??=: Cannot use object of type Dom\HTMLCollection as array
Dom\NamedNodeMap ??: Cannot access offset of type null in isset or empty
Dom\NamedNodeMap ??=: Cannot access offset of type null in isset or empty
Dom\NamedNodeMap ??: Cannot access offset of type array in isset or empty
Dom\NamedNodeMap ??=: Cannot access offset of type array in isset or empty
Dom\NamedNodeMap ??: Cannot access offset of type stdClass in isset or empty
Dom\NamedNodeMap ??=: Cannot access offset of type stdClass in isset or empty
Dom\NamedNodeMap ?? 'dflt'
Dom\NamedNodeMap ??=: Cannot use object of type Dom\NamedNodeMap as array
