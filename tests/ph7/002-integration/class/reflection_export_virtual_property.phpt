--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A slotless property, hooked or native, exports as virtual
--SKIPIF--
<?php if (!extension_loaded("dom") || !extension_loaded("bcmath")) echo "skip needs ext/dom and ext/bcmath"; ?>
--FILE--
<?php
// A property with no slot of its own -- a hooked one with no backing store, or
// a native one its class answers through a handler (every DOM node property,
// BcMath\Number's) -- exports as `virtual`, after readonly, with no default.
class U { public int $v { get => 1; } public readonly int $r; public int $b = 2 { get => $this->b; } }
foreach (['U', 'DOMNode', 'Dom\Element', 'BcMath\Number'] as $c) {
    echo $c, ":\n";
    foreach (explode("\n", (string)new ReflectionClass($c)) as $line) {
        if (str_contains($line, 'Property [')) echo '  ', trim($line), "\n";
    }
}
--EXPECT--
U:
  Property [ public virtual int $v { get; } ]
  Property [ public protected(set) readonly int $r ]
  Property [ public int $b = 2 { get; } ]
DOMNode:
  Property [ public virtual string $nodeName ]
  Property [ public virtual ?string $nodeValue ]
  Property [ public virtual int $nodeType ]
  Property [ public virtual ?DOMNode $parentNode ]
  Property [ public virtual ?DOMElement $parentElement ]
  Property [ public virtual DOMNodeList $childNodes ]
  Property [ public virtual ?DOMNode $firstChild ]
  Property [ public virtual ?DOMNode $lastChild ]
  Property [ public virtual ?DOMNode $previousSibling ]
  Property [ public virtual ?DOMNode $nextSibling ]
  Property [ public virtual ?DOMNamedNodeMap $attributes ]
  Property [ public virtual bool $isConnected ]
  Property [ public virtual ?DOMDocument $ownerDocument ]
  Property [ public virtual ?string $namespaceURI ]
  Property [ public virtual string $prefix ]
  Property [ public virtual ?string $localName ]
  Property [ public virtual ?string $baseURI ]
  Property [ public virtual string $textContent ]
Dom\Element:
  Property [ public virtual int $nodeType ]
  Property [ public virtual string $nodeName ]
  Property [ public virtual string $baseURI ]
  Property [ public virtual bool $isConnected ]
  Property [ public virtual ?Dom\Document $ownerDocument ]
  Property [ public virtual ?Dom\Node $parentNode ]
  Property [ public virtual ?Dom\Element $parentElement ]
  Property [ public virtual Dom\NodeList $childNodes ]
  Property [ public virtual ?Dom\Node $firstChild ]
  Property [ public virtual ?Dom\Node $lastChild ]
  Property [ public virtual ?Dom\Node $previousSibling ]
  Property [ public virtual ?Dom\Node $nextSibling ]
  Property [ public virtual ?string $nodeValue ]
  Property [ public virtual ?string $textContent ]
  Property [ public virtual ?string $namespaceURI ]
  Property [ public virtual ?string $prefix ]
  Property [ public virtual string $localName ]
  Property [ public virtual string $tagName ]
  Property [ public Dom\HTMLCollection $children ]
  Property [ public virtual ?Dom\Element $firstElementChild ]
  Property [ public virtual ?Dom\Element $lastElementChild ]
  Property [ public virtual int $childElementCount ]
  Property [ public virtual ?Dom\Element $previousElementSibling ]
  Property [ public virtual ?Dom\Element $nextElementSibling ]
  Property [ public virtual string $id ]
  Property [ public virtual string $className ]
  Property [ public Dom\TokenList $classList ]
  Property [ public virtual Dom\NamedNodeMap $attributes ]
  Property [ public virtual string $innerHTML ]
  Property [ public virtual string $outerHTML ]
  Property [ public virtual string $substitutedNodeValue ]
BcMath\Number:
  Property [ public protected(set) readonly virtual string $value ]
  Property [ public protected(set) readonly virtual int $scale ]
