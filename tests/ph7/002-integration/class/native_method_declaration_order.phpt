--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Random\Randomizer and Dom\DocumentFragment list their methods in php's order
--SKIPIF--
<?php if (!extension_loaded("dom")) echo "skip needs ext/dom"; ?>
--FILE--
<?php
// php's own declaration order: Randomizer's two float draws sit between
// nextInt() and getInt(), and Dom\DocumentFragment declares appendXml() ahead
// of the ParentNode mixin it inherits.
foreach (['Random\Randomizer', 'Dom\DocumentFragment'] as $c) {
    echo $c, ":\n  ", implode(' ', array_map(fn($m) => $m->name, (new ReflectionClass($c))->getMethods())), "\n";
}
--EXPECT--
Random\Randomizer:
  __construct nextInt nextFloat getFloat getInt getBytes getBytesFromString shuffleArray shuffleBytes pickArrayKeys __serialize __unserialize
Dom\DocumentFragment:
  appendXml append prepend replaceChildren querySelector querySelectorAll getRootNode hasChildNodes normalize cloneNode isEqualNode isSameNode compareDocumentPosition contains lookupPrefix lookupNamespaceURI isDefaultNamespace insertBefore appendChild replaceChild removeChild getLineNo getNodePath C14N C14NFile __sleep __wakeup
