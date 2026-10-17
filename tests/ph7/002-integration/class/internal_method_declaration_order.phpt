--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Internal classes list their methods in php's declaration order
--DESCRIPTION--
ReflectionClass::getMethods() and the export answer a class's own
methods in the order php's stub declares them. The DOM classes, DatePeriod,
DateTimeZone, Dom\HTMLDocument and several Reflection classes declared
theirs here in an order of their own.
--FILE--
<?php
foreach (['DOMDocument', 'DOMElement', 'DOMImplementation', 'DOMNamedNodeMap', 'DOMNode', 'DOMNodeList',
          'DOMText', 'DOMXPath', 'DatePeriod', 'DateTimeZone', 'Dom\HTMLDocument', 'ReflectionConstant',
          'ReflectionFiber', 'ReflectionGenerator'] as $c) {
    echo $c, ': ', implode(' ', array_map(fn($m) => $m->name, (new ReflectionClass($c))->getMethods())), "\n";
}
--EXPECT--
DOMDocument: __construct createAttribute createAttributeNS createCDATASection createComment createDocumentFragment createElement createElementNS createEntityReference createProcessingInstruction createTextNode getElementById getElementsByTagName getElementsByTagNameNS importNode load loadXML normalizeDocument registerNodeClass save loadHTML loadHTMLFile saveHTML saveHTMLFile saveXML schemaValidate schemaValidateSource relaxNGValidate relaxNGValidateSource validate xinclude adoptNode append prepend replaceChildren appendChild C14N C14NFile cloneNode getLineNo getNodePath hasAttributes hasChildNodes insertBefore isDefaultNamespace isSameNode isEqualNode isSupported lookupNamespaceURI lookupPrefix normalize removeChild replaceChild contains getRootNode compareDocumentPosition __sleep __wakeup
DOMElement: __construct getAttribute getAttributeNames getAttributeNS getAttributeNode getAttributeNodeNS getElementsByTagName getElementsByTagNameNS hasAttribute hasAttributeNS removeAttribute removeAttributeNS removeAttributeNode setAttribute setAttributeNS setAttributeNode setAttributeNodeNS setIdAttribute setIdAttributeNS setIdAttributeNode toggleAttribute remove before after replaceWith append prepend replaceChildren insertAdjacentElement insertAdjacentText appendChild C14N C14NFile cloneNode getLineNo getNodePath hasAttributes hasChildNodes insertBefore isDefaultNamespace isSameNode isEqualNode isSupported lookupNamespaceURI lookupPrefix normalize removeChild replaceChild contains getRootNode compareDocumentPosition __sleep __wakeup
DOMImplementation: hasFeature createDocumentType createDocument
DOMNamedNodeMap: getNamedItem getNamedItemNS item count getIterator
DOMNode: appendChild C14N C14NFile cloneNode getLineNo getNodePath hasAttributes hasChildNodes insertBefore isDefaultNamespace isSameNode isEqualNode isSupported lookupNamespaceURI lookupPrefix normalize removeChild replaceChild contains getRootNode compareDocumentPosition __sleep __wakeup
DOMNodeList: count getIterator item
DOMText: __construct isWhitespaceInElementContent isElementContentWhitespace splitText appendData substringData insertData deleteData replaceData replaceWith remove before after appendChild C14N C14NFile cloneNode getLineNo getNodePath hasAttributes hasChildNodes insertBefore isDefaultNamespace isSameNode isEqualNode isSupported lookupNamespaceURI lookupPrefix normalize removeChild replaceChild contains getRootNode compareDocumentPosition __sleep __wakeup
DOMXPath: __construct evaluate query registerNamespace registerPhpFunctions registerPhpFunctionNS quote
DatePeriod: createFromISO8601String __construct getStartDate getEndDate getDateInterval getRecurrences __serialize __unserialize __wakeup __set_state getIterator
DateTimeZone: __construct getName getOffset getTransitions getLocation listAbbreviations listIdentifiers __serialize __unserialize __wakeup __set_state
Dom\HTMLDocument: createEmpty createFromFile createFromString saveXml saveXmlFile saveHtml saveHtmlFile getElementsByTagName getElementsByTagNameNS getElementsByClassName createElement createElementNS createDocumentFragment createTextNode createCDATASection createComment createProcessingInstruction importNode adoptNode createAttribute createAttributeNS getElementById registerNodeClass schemaValidate schemaValidateSource relaxNgValidate relaxNgValidateSource append prepend replaceChildren importLegacyNode querySelector querySelectorAll getRootNode hasChildNodes normalize cloneNode isEqualNode isSameNode compareDocumentPosition contains lookupPrefix lookupNamespaceURI isDefaultNamespace insertBefore appendChild replaceChild removeChild getLineNo getNodePath C14N C14NFile __sleep __wakeup
ReflectionConstant: __construct getName getNamespaceName getShortName getValue isDeprecated getFileName getExtension getExtensionName __toString getAttributes
ReflectionFiber: __construct getFiber getExecutingFile getExecutingLine getCallable getTrace
ReflectionGenerator: __construct getExecutingLine getExecutingFile getTrace getFunction getThis getExecutingGenerator isClosed
