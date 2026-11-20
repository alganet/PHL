--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
innerHTML parses in the context element's own namespace and binds only declared prefixes
--FILE--
<?php
function t($f) { try { echo $f(), "\n"; } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; } }
t(function () { $d = Dom\XMLDocument::createEmpty(); $r = $d->appendChild($d->createElementNS('urn:a', 'r')); $r->innerHTML = '<c><d/></c>text'; return $d->saveXml($r) . ' ' . var_export($r->firstChild->namespaceURI, true) . ' ' . var_export($r->firstChild->firstChild->namespaceURI, true) . ' ' . $r->firstChild->attributes->length; });
t(function () { $d = Dom\XMLDocument::createEmpty(); $p = $d->appendChild($d->createElementNS('urn:p', 'p:r')); $p->innerHTML = '<e/>'; return $d->saveXml($p); });
t(function () { $d = Dom\XMLDocument::createEmpty(); $p = $d->appendChild($d->createElementNS('urn:p', 'p:r')); $p->innerHTML = '<p:c/>'; return $d->saveXml($p); });
t(function () { $d = Dom\XMLDocument::createEmpty(); $p = $d->appendChild($d->createElementNS('urn:p', 'p:r')); $p->innerHTML = '<e/>'; return $d->saveXml($p) . ' ' . var_export($p->firstChild->namespaceURI, true); });
t(function () { $d = Dom\XMLDocument::createFromString('<x xmlns="urn:x"/>'); $r = $d->documentElement->appendChild($d->createElementNS('urn:a', 'r')); $r->innerHTML = '<c/>'; return $d->saveXml() . ' ' . var_export($r->firstChild->namespaceURI, true); });
t(function () { $d = Dom\XMLDocument::createFromString('<x xmlns:q="urn:q"/>'); $r = $d->documentElement->appendChild($d->createElementNS('urn:a', 'r')); $r->innerHTML = '<q:c/><c/>'; return $d->saveXml() . ' ' . var_export($r->lastChild->namespaceURI, true); });
t(function () { $d = Dom\XMLDocument::createEmpty(); $r = $d->appendChild($d->createElement('r')); $r->innerHTML = '<c/>'; return $d->saveXml($r) . ' ' . var_export($r->firstChild->namespaceURI, true); });
t(function () { $d = Dom\XMLDocument::createEmpty(); $r = $d->appendChild($d->createElementNS('urn:a', 'r')); $r->setAttributeNS('http://www.w3.org/2000/xmlns/', 'xmlns:z', 'urn:z'); $r->innerHTML = '<z:c/>'; return $d->saveXml($r); });
t(function () { $d = Dom\XMLDocument::createEmpty(); $r = $d->appendChild($d->createElementNS('urn:a', 'r')); $r->innerHTML = '<c xmlns="urn:b"><d/></c>'; return $d->saveXml($r); });
t(function () { $d = Dom\XMLDocument::createFromString('<x xmlns="urn:x"/>'); $r = $d->documentElement->appendChild($d->createElement('r')); $r->innerHTML = '<c/>'; return $d->saveXml() . ' ' . var_export($r->firstChild->namespaceURI, true); });
t(function () { $d = Dom\XMLDocument::createFromString('<x xmlns="urn:x"><q:r xmlns:q="urn:q"/></x>'); $r = $d->documentElement->firstChild; $r->innerHTML = '<c/><q:d/>'; return $d->saveXml() . ' ' . var_export($r->firstChild->namespaceURI, true); });
t(function () { $d = Dom\XMLDocument::createFromString('<x xmlns="urn:x"><r/></x>'); $r = $d->documentElement->firstChild; $r->innerHTML = '<c/>'; return $d->saveXml() . ' ' . var_export($r->firstChild->namespaceURI, true); });
t(function () { $d = Dom\XMLDocument::createFromString('<x><r xmlns=""/></x>'); $r = $d->documentElement->firstChild; $r->innerHTML = '<c/>'; return $d->saveXml() . ' ' . var_export($r->firstChild->namespaceURI, true); });
t(function () { $d = Dom\XMLDocument::createFromString('<x xmlns:q="urn:q"/>'); $r = $d->documentElement->appendChild($d->createElementNS('urn:q', 'q:r')); $r->innerHTML = '<c/>'; return $d->saveXml() . ' ' . var_export($r->firstChild->namespaceURI, true); });
--EXPECT--
<r xmlns="urn:a"><c><d/></c>text</r> 'urn:a' 'urn:a' 0
DOMException: XML fragment is not well-formed
DOMException: XML fragment is not well-formed
DOMException: XML fragment is not well-formed
<?xml version="1.0" encoding="UTF-8"?>
<x xmlns="urn:x"><r xmlns="urn:a"><c/></r></x> 'urn:a'
<?xml version="1.0" encoding="UTF-8"?>
<x xmlns:q="urn:q"><r xmlns="urn:a"><q:c/><c/></r></x> 'urn:a'
<r><c/></r> NULL
<r xmlns="urn:a" xmlns:z="urn:z"><z:c/></r>
<r xmlns="urn:a"><c xmlns="urn:b"><d/></c></r>
<?xml version="1.0" encoding="UTF-8"?>
<x xmlns="urn:x"><r xmlns=""><c xmlns="urn:x"/></r></x> 'urn:x'
<?xml version="1.0" encoding="UTF-8"?>
<x xmlns="urn:x"><q:r xmlns:q="urn:q"><c/><q:d/></q:r></x> 'urn:x'
<?xml version="1.0" encoding="UTF-8"?>
<x xmlns="urn:x"><r><c/></r></x> 'urn:x'
<?xml version="1.0" encoding="UTF-8"?>
<x><r xmlns=""><c/></r></x> NULL
<?xml version="1.0" encoding="UTF-8"?>
<x xmlns:q="urn:q"><q:r><c/></q:r></x> NULL
