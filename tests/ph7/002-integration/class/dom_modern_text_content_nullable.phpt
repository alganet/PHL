--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\Node::$textContent is ?string: null empties the node
--DESCRIPTION--
The modern family declares textContent on Dom\Node as ?string, so null is
accepted and empties the node as "" does, and a wrong type names
Dom\Node::$textContent of type ?string. The legacy DOMNode::$textContent
stays string and refuses null.
--FILE--
<?php
$x = Dom\XMLDocument::createFromString('<c>t<?pi v?><e>z</e></c>');
$c = $x->documentElement;
foreach ([[$c->firstChild, null], [$c->firstChild->nextSibling, null], [$c->lastChild, null], [$c, []], [$c->firstChild ?? $c, new stdClass]] as [$n, $v]) {
  try { $n->textContent = $v; echo get_class($n), ": ", var_export($n->textContent, true), "\n"; }
  catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
echo $x->saveXml(), "\n";
$l = new DOMDocument; $l->loadXML('<c>t</c>');
try { $l->documentElement->firstChild->textContent = null; echo "legacy null: ", var_export($l->documentElement->textContent, true), "\n"; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { $l->documentElement->textContent = []; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { $x->documentElement->nodeValue = []; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { $l->documentElement->nodeValue = []; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }

--EXPECT--
Dom\Text: ''
Dom\ProcessingInstruction: ''
Dom\Element: ''
TypeError: Cannot assign array to property Dom\Node::$textContent of type ?string
TypeError: Cannot assign stdClass to property Dom\Node::$textContent of type ?string
<?xml version="1.0" encoding="UTF-8"?>
<c><?pi ?><e></e></c>
TypeError: Cannot assign null to property DOMNode::$textContent of type string
TypeError: Cannot assign array to property DOMNode::$textContent of type string
Error: Cannot modify readonly property Dom\Element::$nodeValue
TypeError: Cannot assign array to property DOMNode::$nodeValue of type ?string
