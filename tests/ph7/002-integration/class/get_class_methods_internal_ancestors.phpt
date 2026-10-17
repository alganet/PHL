--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_class_methods() lists an internal ancestor's methods in its declaration order
--DESCRIPTION--
php lists a class's methods own-first and then each ancestor's in that
ancestor's declaration order. An internal ancestor's methods have no source
line to sort by, and the subclass's copy of them is in its inheritance walk's
order -- reversed for every level -- so DOMText listed DOMNode's methods
backwards, as did an exception two levels under Exception or Error
(ArgumentCountError). Each internal level is now ordered by its own table.
--FILE--
<?php
foreach (['DOMText', 'DOMComment', 'ArgumentCountError', 'CallbackFilterIterator', 'RecursiveArrayIterator'] as $c) {
    echo $c, ': ', implode(' ', get_class_methods($c)), "\n";
}
class MyText extends DOMText { function own() {} }
echo 'MyText: ', implode(' ', array_slice(get_class_methods('MyText'), 0, 8)), "\n";
--EXPECT--
DOMText: __construct isWhitespaceInElementContent isElementContentWhitespace splitText appendData substringData insertData deleteData replaceData replaceWith remove before after appendChild C14N C14NFile cloneNode getLineNo getNodePath hasAttributes hasChildNodes insertBefore isDefaultNamespace isSameNode isEqualNode isSupported lookupNamespaceURI lookupPrefix normalize removeChild replaceChild contains getRootNode compareDocumentPosition __sleep __wakeup
DOMComment: __construct appendData substringData insertData deleteData replaceData replaceWith remove before after appendChild C14N C14NFile cloneNode getLineNo getNodePath hasAttributes hasChildNodes insertBefore isDefaultNamespace isSameNode isEqualNode isSupported lookupNamespaceURI lookupPrefix normalize removeChild replaceChild contains getRootNode compareDocumentPosition __sleep __wakeup
ArgumentCountError: __construct __wakeup getMessage getCode getFile getLine getTrace getPrevious getTraceAsString __toString
CallbackFilterIterator: __construct accept rewind next getInnerIterator valid key current
RecursiveArrayIterator: hasChildren getChildren __construct offsetExists offsetGet offsetSet offsetUnset append getArrayCopy count getFlags setFlags asort ksort uasort uksort natsort natcasesort unserialize serialize __serialize __unserialize rewind current key next valid seek __debugInfo
MyText: own __construct isWhitespaceInElementContent isElementContentWhitespace splitText appendData substringData insertData
