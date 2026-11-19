--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php 8.4's appendChild, insertBefore and replaceChild run the DOM standard's validity steps in its order -- receiver kind, document, reference, ancestor and node kind, then the document rules -- across every receiver and node kind
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
function mk($kind, $d) {
    switch ($kind) {
        case 'doc': return $d;
        case 'elem': return $d->createElement('e');
        case 'frag': $f = $d->createDocumentFragment(); return $f;
        case 'frag2': $f = $d->createDocumentFragment(); $f->append($d->createElement('a'), $d->createElement('b')); return $f;
        case 'fragt': $f = $d->createDocumentFragment(); $f->append('t'); return $f;
        case 'text': return $d->createTextNode('t');
        case 'cdata': return $d instanceof Dom\XMLDocument ? $d->createCDATASection('c') : $d->createComment('c');
        case 'comment': return $d->createComment('c');
        case 'pi': return $d->createProcessingInstruction('p', 'x');
        case 'attr': return $d->createAttribute('a');
        case 'doctype': return $d->doctype;
        case 'root': return $d->documentElement;
        case 'child': return $d->documentElement->firstChild;
    }
}
$kinds = ['doc','elem','frag','frag2','fragt','text','cdata','comment','pi','attr','doctype','root','child'];
foreach (['xml','html'] as $flav) foreach ($kinds as $rk) foreach ($kinds as $nk) foreach (['append','before','beforeX','replace'] as $op) {
    $d = $flav === 'xml' ? Dom\XMLDocument::createFromString('<!DOCTYPE r><r><c/></r>') : Dom\HTMLDocument::createFromString('<!DOCTYPE html><html><body></body></html>', LIBXML_NOERROR);
    $r = mk($rk, $d); $n = mk($nk, $d);
    if ($r === null || $n === null) continue;
    /* php corrupts its own heap replacing the doctype with these (munmap_chunk) */
    if ($rk === 'doc' && $op === 'replace' && in_array($nk, ['comment', 'pi', 'cdata'], true)) continue;
    try {
        switch ($op) {
            case 'append': $r->appendChild($n); break;
            case 'before': $r->insertBefore($n, $r->firstChild); break;
            case 'beforeX': $r->insertBefore($n, $d->createElement('x')); break;
            case 'replace': $r->replaceChild($n, $r->firstChild ?? $d->createElement('x')); break;
        }
        $res = 'ok';
    } catch (Throwable $e) { $res = get_class($e) . ':' . $e->getMessage(); }
    echo "$flav $rk $nk $op: $res\n";
}
--EXPECT--
xml doc doc append: DOMException:Hierarchy Request Error
xml doc doc before: DOMException:Hierarchy Request Error
xml doc doc beforeX: DOMException:Not Found Error
xml doc doc replace: DOMException:Hierarchy Request Error
xml doc elem append: DOMException:Cannot have more than one element child in a document
xml doc elem before: DOMException:Cannot have more than one element child in a document
xml doc elem beforeX: DOMException:Not Found Error
xml doc elem replace: DOMException:Cannot have more than one element child in a document
xml doc frag append: ok
xml doc frag before: ok
xml doc frag beforeX: DOMException:Not Found Error
xml doc frag replace: ok
xml doc frag2 append: DOMException:Cannot have more than one element child in a document
xml doc frag2 before: DOMException:Cannot have more than one element child in a document
xml doc frag2 beforeX: DOMException:Not Found Error
xml doc frag2 replace: DOMException:Cannot have more than one element child in a document
xml doc fragt append: DOMException:Cannot insert text as a child of a document
xml doc fragt before: DOMException:Cannot insert text as a child of a document
xml doc fragt beforeX: DOMException:Not Found Error
xml doc fragt replace: DOMException:Cannot insert text as a child of a document
xml doc text append: DOMException:Cannot insert text as a child of a document
xml doc text before: DOMException:Cannot insert text as a child of a document
xml doc text beforeX: DOMException:Not Found Error
xml doc text replace: DOMException:Cannot insert text as a child of a document
xml doc cdata append: DOMException:Cannot insert text as a child of a document
xml doc cdata before: DOMException:Cannot insert text as a child of a document
xml doc cdata beforeX: DOMException:Not Found Error
xml doc comment append: ok
xml doc comment before: ok
xml doc comment beforeX: DOMException:Not Found Error
xml doc pi append: ok
xml doc pi before: ok
xml doc pi beforeX: DOMException:Not Found Error
xml doc attr append: DOMException:Hierarchy Request Error
xml doc attr before: DOMException:Hierarchy Request Error
xml doc attr beforeX: DOMException:Not Found Error
xml doc attr replace: DOMException:Hierarchy Request Error
xml doc doctype append: DOMException:Cannot have more than one document type
xml doc doctype before: DOMException:Cannot have more than one document type
xml doc doctype beforeX: DOMException:Not Found Error
xml doc doctype replace: ok
xml doc root append: DOMException:Cannot have more than one element child in a document
xml doc root before: DOMException:Cannot have more than one element child in a document
xml doc root beforeX: DOMException:Not Found Error
xml doc root replace: DOMException:Cannot have more than one element child in a document
xml doc child append: DOMException:Cannot have more than one element child in a document
xml doc child before: DOMException:Cannot have more than one element child in a document
xml doc child beforeX: DOMException:Not Found Error
xml doc child replace: DOMException:Cannot have more than one element child in a document
xml elem doc append: DOMException:Hierarchy Request Error
xml elem doc before: DOMException:Hierarchy Request Error
xml elem doc beforeX: DOMException:Not Found Error
xml elem doc replace: DOMException:Hierarchy Request Error
xml elem elem append: ok
xml elem elem before: ok
xml elem elem beforeX: DOMException:Not Found Error
xml elem elem replace: DOMException:Not Found Error
xml elem frag append: ok
xml elem frag before: ok
xml elem frag beforeX: DOMException:Not Found Error
xml elem frag replace: DOMException:Not Found Error
xml elem frag2 append: ok
xml elem frag2 before: ok
xml elem frag2 beforeX: DOMException:Not Found Error
xml elem frag2 replace: DOMException:Not Found Error
xml elem fragt append: ok
xml elem fragt before: ok
xml elem fragt beforeX: DOMException:Not Found Error
xml elem fragt replace: DOMException:Not Found Error
xml elem text append: ok
xml elem text before: ok
xml elem text beforeX: DOMException:Not Found Error
xml elem text replace: DOMException:Not Found Error
xml elem cdata append: ok
xml elem cdata before: ok
xml elem cdata beforeX: DOMException:Not Found Error
xml elem cdata replace: DOMException:Not Found Error
xml elem comment append: ok
xml elem comment before: ok
xml elem comment beforeX: DOMException:Not Found Error
xml elem comment replace: DOMException:Not Found Error
xml elem pi append: ok
xml elem pi before: ok
xml elem pi beforeX: DOMException:Not Found Error
xml elem pi replace: DOMException:Not Found Error
xml elem attr append: DOMException:Hierarchy Request Error
xml elem attr before: DOMException:Hierarchy Request Error
xml elem attr beforeX: DOMException:Not Found Error
xml elem attr replace: DOMException:Not Found Error
xml elem doctype append: DOMException:Cannot insert a document type into anything other than a document
xml elem doctype before: DOMException:Cannot insert a document type into anything other than a document
xml elem doctype beforeX: DOMException:Not Found Error
xml elem doctype replace: DOMException:Not Found Error
xml elem root append: ok
xml elem root before: ok
xml elem root beforeX: DOMException:Not Found Error
xml elem root replace: DOMException:Not Found Error
xml elem child append: ok
xml elem child before: ok
xml elem child beforeX: DOMException:Not Found Error
xml elem child replace: DOMException:Not Found Error
xml frag doc append: DOMException:Hierarchy Request Error
xml frag doc before: DOMException:Hierarchy Request Error
xml frag doc beforeX: DOMException:Not Found Error
xml frag doc replace: DOMException:Hierarchy Request Error
xml frag elem append: ok
xml frag elem before: ok
xml frag elem beforeX: DOMException:Not Found Error
xml frag elem replace: DOMException:Not Found Error
xml frag frag append: ok
xml frag frag before: ok
xml frag frag beforeX: DOMException:Not Found Error
xml frag frag replace: DOMException:Not Found Error
xml frag frag2 append: ok
xml frag frag2 before: ok
xml frag frag2 beforeX: DOMException:Not Found Error
xml frag frag2 replace: DOMException:Not Found Error
xml frag fragt append: ok
xml frag fragt before: ok
xml frag fragt beforeX: DOMException:Not Found Error
xml frag fragt replace: DOMException:Not Found Error
xml frag text append: ok
xml frag text before: ok
xml frag text beforeX: DOMException:Not Found Error
xml frag text replace: DOMException:Not Found Error
xml frag cdata append: ok
xml frag cdata before: ok
xml frag cdata beforeX: DOMException:Not Found Error
xml frag cdata replace: DOMException:Not Found Error
xml frag comment append: ok
xml frag comment before: ok
xml frag comment beforeX: DOMException:Not Found Error
xml frag comment replace: DOMException:Not Found Error
xml frag pi append: ok
xml frag pi before: ok
xml frag pi beforeX: DOMException:Not Found Error
xml frag pi replace: DOMException:Not Found Error
xml frag attr append: DOMException:Hierarchy Request Error
xml frag attr before: DOMException:Hierarchy Request Error
xml frag attr beforeX: DOMException:Not Found Error
xml frag attr replace: DOMException:Not Found Error
xml frag doctype append: DOMException:Cannot insert a document type into anything other than a document
xml frag doctype before: DOMException:Cannot insert a document type into anything other than a document
xml frag doctype beforeX: DOMException:Not Found Error
xml frag doctype replace: DOMException:Not Found Error
xml frag root append: ok
xml frag root before: ok
xml frag root beforeX: DOMException:Not Found Error
xml frag root replace: DOMException:Not Found Error
xml frag child append: ok
xml frag child before: ok
xml frag child beforeX: DOMException:Not Found Error
xml frag child replace: DOMException:Not Found Error
xml frag2 doc append: DOMException:Hierarchy Request Error
xml frag2 doc before: DOMException:Hierarchy Request Error
xml frag2 doc beforeX: DOMException:Not Found Error
xml frag2 doc replace: DOMException:Hierarchy Request Error
xml frag2 elem append: ok
xml frag2 elem before: ok
xml frag2 elem beforeX: DOMException:Not Found Error
xml frag2 elem replace: ok
xml frag2 frag append: ok
xml frag2 frag before: ok
xml frag2 frag beforeX: DOMException:Not Found Error
xml frag2 frag replace: ok
xml frag2 frag2 append: ok
xml frag2 frag2 before: ok
xml frag2 frag2 beforeX: DOMException:Not Found Error
xml frag2 frag2 replace: ok
xml frag2 fragt append: ok
xml frag2 fragt before: ok
xml frag2 fragt beforeX: DOMException:Not Found Error
xml frag2 fragt replace: ok
xml frag2 text append: ok
xml frag2 text before: ok
xml frag2 text beforeX: DOMException:Not Found Error
xml frag2 text replace: ok
xml frag2 cdata append: ok
xml frag2 cdata before: ok
xml frag2 cdata beforeX: DOMException:Not Found Error
xml frag2 cdata replace: ok
xml frag2 comment append: ok
xml frag2 comment before: ok
xml frag2 comment beforeX: DOMException:Not Found Error
xml frag2 comment replace: ok
xml frag2 pi append: ok
xml frag2 pi before: ok
xml frag2 pi beforeX: DOMException:Not Found Error
xml frag2 pi replace: ok
xml frag2 attr append: DOMException:Hierarchy Request Error
xml frag2 attr before: DOMException:Hierarchy Request Error
xml frag2 attr beforeX: DOMException:Not Found Error
xml frag2 attr replace: DOMException:Hierarchy Request Error
xml frag2 doctype append: DOMException:Cannot insert a document type into anything other than a document
xml frag2 doctype before: DOMException:Cannot insert a document type into anything other than a document
xml frag2 doctype beforeX: DOMException:Not Found Error
xml frag2 doctype replace: DOMException:Cannot insert a document type into anything other than a document
xml frag2 root append: ok
xml frag2 root before: ok
xml frag2 root beforeX: DOMException:Not Found Error
xml frag2 root replace: ok
xml frag2 child append: ok
xml frag2 child before: ok
xml frag2 child beforeX: DOMException:Not Found Error
xml frag2 child replace: ok
xml fragt doc append: DOMException:Hierarchy Request Error
xml fragt doc before: DOMException:Hierarchy Request Error
xml fragt doc beforeX: DOMException:Not Found Error
xml fragt doc replace: DOMException:Hierarchy Request Error
xml fragt elem append: ok
xml fragt elem before: ok
xml fragt elem beforeX: DOMException:Not Found Error
xml fragt elem replace: ok
xml fragt frag append: ok
xml fragt frag before: ok
xml fragt frag beforeX: DOMException:Not Found Error
xml fragt frag replace: ok
xml fragt frag2 append: ok
xml fragt frag2 before: ok
xml fragt frag2 beforeX: DOMException:Not Found Error
xml fragt frag2 replace: ok
xml fragt fragt append: ok
xml fragt fragt before: ok
xml fragt fragt beforeX: DOMException:Not Found Error
xml fragt fragt replace: ok
xml fragt text append: ok
xml fragt text before: ok
xml fragt text beforeX: DOMException:Not Found Error
xml fragt text replace: ok
xml fragt cdata append: ok
xml fragt cdata before: ok
xml fragt cdata beforeX: DOMException:Not Found Error
xml fragt cdata replace: ok
xml fragt comment append: ok
xml fragt comment before: ok
xml fragt comment beforeX: DOMException:Not Found Error
xml fragt comment replace: ok
xml fragt pi append: ok
xml fragt pi before: ok
xml fragt pi beforeX: DOMException:Not Found Error
xml fragt pi replace: ok
xml fragt attr append: DOMException:Hierarchy Request Error
xml fragt attr before: DOMException:Hierarchy Request Error
xml fragt attr beforeX: DOMException:Not Found Error
xml fragt attr replace: DOMException:Hierarchy Request Error
xml fragt doctype append: DOMException:Cannot insert a document type into anything other than a document
xml fragt doctype before: DOMException:Cannot insert a document type into anything other than a document
xml fragt doctype beforeX: DOMException:Not Found Error
xml fragt doctype replace: DOMException:Cannot insert a document type into anything other than a document
xml fragt root append: ok
xml fragt root before: ok
xml fragt root beforeX: DOMException:Not Found Error
xml fragt root replace: ok
xml fragt child append: ok
xml fragt child before: ok
xml fragt child beforeX: DOMException:Not Found Error
xml fragt child replace: ok
xml text doc append: DOMException:Hierarchy Request Error
xml text doc before: DOMException:Hierarchy Request Error
xml text doc beforeX: DOMException:Hierarchy Request Error
xml text doc replace: DOMException:Hierarchy Request Error
xml text elem append: DOMException:Hierarchy Request Error
xml text elem before: DOMException:Hierarchy Request Error
xml text elem beforeX: DOMException:Hierarchy Request Error
xml text elem replace: DOMException:Hierarchy Request Error
xml text frag append: DOMException:Hierarchy Request Error
xml text frag before: DOMException:Hierarchy Request Error
xml text frag beforeX: DOMException:Hierarchy Request Error
xml text frag replace: DOMException:Hierarchy Request Error
xml text frag2 append: DOMException:Hierarchy Request Error
xml text frag2 before: DOMException:Hierarchy Request Error
xml text frag2 beforeX: DOMException:Hierarchy Request Error
xml text frag2 replace: DOMException:Hierarchy Request Error
xml text fragt append: DOMException:Hierarchy Request Error
xml text fragt before: DOMException:Hierarchy Request Error
xml text fragt beforeX: DOMException:Hierarchy Request Error
xml text fragt replace: DOMException:Hierarchy Request Error
xml text text append: DOMException:Hierarchy Request Error
xml text text before: DOMException:Hierarchy Request Error
xml text text beforeX: DOMException:Hierarchy Request Error
xml text text replace: DOMException:Hierarchy Request Error
xml text cdata append: DOMException:Hierarchy Request Error
xml text cdata before: DOMException:Hierarchy Request Error
xml text cdata beforeX: DOMException:Hierarchy Request Error
xml text cdata replace: DOMException:Hierarchy Request Error
xml text comment append: DOMException:Hierarchy Request Error
xml text comment before: DOMException:Hierarchy Request Error
xml text comment beforeX: DOMException:Hierarchy Request Error
xml text comment replace: DOMException:Hierarchy Request Error
xml text pi append: DOMException:Hierarchy Request Error
xml text pi before: DOMException:Hierarchy Request Error
xml text pi beforeX: DOMException:Hierarchy Request Error
xml text pi replace: DOMException:Hierarchy Request Error
xml text attr append: DOMException:Hierarchy Request Error
xml text attr before: DOMException:Hierarchy Request Error
xml text attr beforeX: DOMException:Hierarchy Request Error
xml text attr replace: DOMException:Hierarchy Request Error
xml text doctype append: DOMException:Hierarchy Request Error
xml text doctype before: DOMException:Hierarchy Request Error
xml text doctype beforeX: DOMException:Hierarchy Request Error
xml text doctype replace: DOMException:Hierarchy Request Error
xml text root append: DOMException:Hierarchy Request Error
xml text root before: DOMException:Hierarchy Request Error
xml text root beforeX: DOMException:Hierarchy Request Error
xml text root replace: DOMException:Hierarchy Request Error
xml text child append: DOMException:Hierarchy Request Error
xml text child before: DOMException:Hierarchy Request Error
xml text child beforeX: DOMException:Hierarchy Request Error
xml text child replace: DOMException:Hierarchy Request Error
xml cdata doc append: DOMException:Hierarchy Request Error
xml cdata doc before: DOMException:Hierarchy Request Error
xml cdata doc beforeX: DOMException:Hierarchy Request Error
xml cdata doc replace: DOMException:Hierarchy Request Error
xml cdata elem append: DOMException:Hierarchy Request Error
xml cdata elem before: DOMException:Hierarchy Request Error
xml cdata elem beforeX: DOMException:Hierarchy Request Error
xml cdata elem replace: DOMException:Hierarchy Request Error
xml cdata frag append: DOMException:Hierarchy Request Error
xml cdata frag before: DOMException:Hierarchy Request Error
xml cdata frag beforeX: DOMException:Hierarchy Request Error
xml cdata frag replace: DOMException:Hierarchy Request Error
xml cdata frag2 append: DOMException:Hierarchy Request Error
xml cdata frag2 before: DOMException:Hierarchy Request Error
xml cdata frag2 beforeX: DOMException:Hierarchy Request Error
xml cdata frag2 replace: DOMException:Hierarchy Request Error
xml cdata fragt append: DOMException:Hierarchy Request Error
xml cdata fragt before: DOMException:Hierarchy Request Error
xml cdata fragt beforeX: DOMException:Hierarchy Request Error
xml cdata fragt replace: DOMException:Hierarchy Request Error
xml cdata text append: DOMException:Hierarchy Request Error
xml cdata text before: DOMException:Hierarchy Request Error
xml cdata text beforeX: DOMException:Hierarchy Request Error
xml cdata text replace: DOMException:Hierarchy Request Error
xml cdata cdata append: DOMException:Hierarchy Request Error
xml cdata cdata before: DOMException:Hierarchy Request Error
xml cdata cdata beforeX: DOMException:Hierarchy Request Error
xml cdata cdata replace: DOMException:Hierarchy Request Error
xml cdata comment append: DOMException:Hierarchy Request Error
xml cdata comment before: DOMException:Hierarchy Request Error
xml cdata comment beforeX: DOMException:Hierarchy Request Error
xml cdata comment replace: DOMException:Hierarchy Request Error
xml cdata pi append: DOMException:Hierarchy Request Error
xml cdata pi before: DOMException:Hierarchy Request Error
xml cdata pi beforeX: DOMException:Hierarchy Request Error
xml cdata pi replace: DOMException:Hierarchy Request Error
xml cdata attr append: DOMException:Hierarchy Request Error
xml cdata attr before: DOMException:Hierarchy Request Error
xml cdata attr beforeX: DOMException:Hierarchy Request Error
xml cdata attr replace: DOMException:Hierarchy Request Error
xml cdata doctype append: DOMException:Hierarchy Request Error
xml cdata doctype before: DOMException:Hierarchy Request Error
xml cdata doctype beforeX: DOMException:Hierarchy Request Error
xml cdata doctype replace: DOMException:Hierarchy Request Error
xml cdata root append: DOMException:Hierarchy Request Error
xml cdata root before: DOMException:Hierarchy Request Error
xml cdata root beforeX: DOMException:Hierarchy Request Error
xml cdata root replace: DOMException:Hierarchy Request Error
xml cdata child append: DOMException:Hierarchy Request Error
xml cdata child before: DOMException:Hierarchy Request Error
xml cdata child beforeX: DOMException:Hierarchy Request Error
xml cdata child replace: DOMException:Hierarchy Request Error
xml comment doc append: DOMException:Hierarchy Request Error
xml comment doc before: DOMException:Hierarchy Request Error
xml comment doc beforeX: DOMException:Hierarchy Request Error
xml comment doc replace: DOMException:Hierarchy Request Error
xml comment elem append: DOMException:Hierarchy Request Error
xml comment elem before: DOMException:Hierarchy Request Error
xml comment elem beforeX: DOMException:Hierarchy Request Error
xml comment elem replace: DOMException:Hierarchy Request Error
xml comment frag append: DOMException:Hierarchy Request Error
xml comment frag before: DOMException:Hierarchy Request Error
xml comment frag beforeX: DOMException:Hierarchy Request Error
xml comment frag replace: DOMException:Hierarchy Request Error
xml comment frag2 append: DOMException:Hierarchy Request Error
xml comment frag2 before: DOMException:Hierarchy Request Error
xml comment frag2 beforeX: DOMException:Hierarchy Request Error
xml comment frag2 replace: DOMException:Hierarchy Request Error
xml comment fragt append: DOMException:Hierarchy Request Error
xml comment fragt before: DOMException:Hierarchy Request Error
xml comment fragt beforeX: DOMException:Hierarchy Request Error
xml comment fragt replace: DOMException:Hierarchy Request Error
xml comment text append: DOMException:Hierarchy Request Error
xml comment text before: DOMException:Hierarchy Request Error
xml comment text beforeX: DOMException:Hierarchy Request Error
xml comment text replace: DOMException:Hierarchy Request Error
xml comment cdata append: DOMException:Hierarchy Request Error
xml comment cdata before: DOMException:Hierarchy Request Error
xml comment cdata beforeX: DOMException:Hierarchy Request Error
xml comment cdata replace: DOMException:Hierarchy Request Error
xml comment comment append: DOMException:Hierarchy Request Error
xml comment comment before: DOMException:Hierarchy Request Error
xml comment comment beforeX: DOMException:Hierarchy Request Error
xml comment comment replace: DOMException:Hierarchy Request Error
xml comment pi append: DOMException:Hierarchy Request Error
xml comment pi before: DOMException:Hierarchy Request Error
xml comment pi beforeX: DOMException:Hierarchy Request Error
xml comment pi replace: DOMException:Hierarchy Request Error
xml comment attr append: DOMException:Hierarchy Request Error
xml comment attr before: DOMException:Hierarchy Request Error
xml comment attr beforeX: DOMException:Hierarchy Request Error
xml comment attr replace: DOMException:Hierarchy Request Error
xml comment doctype append: DOMException:Hierarchy Request Error
xml comment doctype before: DOMException:Hierarchy Request Error
xml comment doctype beforeX: DOMException:Hierarchy Request Error
xml comment doctype replace: DOMException:Hierarchy Request Error
xml comment root append: DOMException:Hierarchy Request Error
xml comment root before: DOMException:Hierarchy Request Error
xml comment root beforeX: DOMException:Hierarchy Request Error
xml comment root replace: DOMException:Hierarchy Request Error
xml comment child append: DOMException:Hierarchy Request Error
xml comment child before: DOMException:Hierarchy Request Error
xml comment child beforeX: DOMException:Hierarchy Request Error
xml comment child replace: DOMException:Hierarchy Request Error
xml pi doc append: DOMException:Hierarchy Request Error
xml pi doc before: DOMException:Hierarchy Request Error
xml pi doc beforeX: DOMException:Hierarchy Request Error
xml pi doc replace: DOMException:Hierarchy Request Error
xml pi elem append: DOMException:Hierarchy Request Error
xml pi elem before: DOMException:Hierarchy Request Error
xml pi elem beforeX: DOMException:Hierarchy Request Error
xml pi elem replace: DOMException:Hierarchy Request Error
xml pi frag append: DOMException:Hierarchy Request Error
xml pi frag before: DOMException:Hierarchy Request Error
xml pi frag beforeX: DOMException:Hierarchy Request Error
xml pi frag replace: DOMException:Hierarchy Request Error
xml pi frag2 append: DOMException:Hierarchy Request Error
xml pi frag2 before: DOMException:Hierarchy Request Error
xml pi frag2 beforeX: DOMException:Hierarchy Request Error
xml pi frag2 replace: DOMException:Hierarchy Request Error
xml pi fragt append: DOMException:Hierarchy Request Error
xml pi fragt before: DOMException:Hierarchy Request Error
xml pi fragt beforeX: DOMException:Hierarchy Request Error
xml pi fragt replace: DOMException:Hierarchy Request Error
xml pi text append: DOMException:Hierarchy Request Error
xml pi text before: DOMException:Hierarchy Request Error
xml pi text beforeX: DOMException:Hierarchy Request Error
xml pi text replace: DOMException:Hierarchy Request Error
xml pi cdata append: DOMException:Hierarchy Request Error
xml pi cdata before: DOMException:Hierarchy Request Error
xml pi cdata beforeX: DOMException:Hierarchy Request Error
xml pi cdata replace: DOMException:Hierarchy Request Error
xml pi comment append: DOMException:Hierarchy Request Error
xml pi comment before: DOMException:Hierarchy Request Error
xml pi comment beforeX: DOMException:Hierarchy Request Error
xml pi comment replace: DOMException:Hierarchy Request Error
xml pi pi append: DOMException:Hierarchy Request Error
xml pi pi before: DOMException:Hierarchy Request Error
xml pi pi beforeX: DOMException:Hierarchy Request Error
xml pi pi replace: DOMException:Hierarchy Request Error
xml pi attr append: DOMException:Hierarchy Request Error
xml pi attr before: DOMException:Hierarchy Request Error
xml pi attr beforeX: DOMException:Hierarchy Request Error
xml pi attr replace: DOMException:Hierarchy Request Error
xml pi doctype append: DOMException:Hierarchy Request Error
xml pi doctype before: DOMException:Hierarchy Request Error
xml pi doctype beforeX: DOMException:Hierarchy Request Error
xml pi doctype replace: DOMException:Hierarchy Request Error
xml pi root append: DOMException:Hierarchy Request Error
xml pi root before: DOMException:Hierarchy Request Error
xml pi root beforeX: DOMException:Hierarchy Request Error
xml pi root replace: DOMException:Hierarchy Request Error
xml pi child append: DOMException:Hierarchy Request Error
xml pi child before: DOMException:Hierarchy Request Error
xml pi child beforeX: DOMException:Hierarchy Request Error
xml pi child replace: DOMException:Hierarchy Request Error
xml attr doc append: DOMException:Hierarchy Request Error
xml attr doc before: DOMException:Hierarchy Request Error
xml attr doc beforeX: DOMException:Hierarchy Request Error
xml attr doc replace: DOMException:Hierarchy Request Error
xml attr elem append: DOMException:Hierarchy Request Error
xml attr elem before: DOMException:Hierarchy Request Error
xml attr elem beforeX: DOMException:Hierarchy Request Error
xml attr elem replace: DOMException:Hierarchy Request Error
xml attr frag append: DOMException:Hierarchy Request Error
xml attr frag before: DOMException:Hierarchy Request Error
xml attr frag beforeX: DOMException:Hierarchy Request Error
xml attr frag replace: DOMException:Hierarchy Request Error
xml attr frag2 append: DOMException:Hierarchy Request Error
xml attr frag2 before: DOMException:Hierarchy Request Error
xml attr frag2 beforeX: DOMException:Hierarchy Request Error
xml attr frag2 replace: DOMException:Hierarchy Request Error
xml attr fragt append: DOMException:Hierarchy Request Error
xml attr fragt before: DOMException:Hierarchy Request Error
xml attr fragt beforeX: DOMException:Hierarchy Request Error
xml attr fragt replace: DOMException:Hierarchy Request Error
xml attr text append: DOMException:Hierarchy Request Error
xml attr text before: DOMException:Hierarchy Request Error
xml attr text beforeX: DOMException:Hierarchy Request Error
xml attr text replace: DOMException:Hierarchy Request Error
xml attr cdata append: DOMException:Hierarchy Request Error
xml attr cdata before: DOMException:Hierarchy Request Error
xml attr cdata beforeX: DOMException:Hierarchy Request Error
xml attr cdata replace: DOMException:Hierarchy Request Error
xml attr comment append: DOMException:Hierarchy Request Error
xml attr comment before: DOMException:Hierarchy Request Error
xml attr comment beforeX: DOMException:Hierarchy Request Error
xml attr comment replace: DOMException:Hierarchy Request Error
xml attr pi append: DOMException:Hierarchy Request Error
xml attr pi before: DOMException:Hierarchy Request Error
xml attr pi beforeX: DOMException:Hierarchy Request Error
xml attr pi replace: DOMException:Hierarchy Request Error
xml attr attr append: DOMException:Hierarchy Request Error
xml attr attr before: DOMException:Hierarchy Request Error
xml attr attr beforeX: DOMException:Hierarchy Request Error
xml attr attr replace: DOMException:Hierarchy Request Error
xml attr doctype append: DOMException:Hierarchy Request Error
xml attr doctype before: DOMException:Hierarchy Request Error
xml attr doctype beforeX: DOMException:Hierarchy Request Error
xml attr doctype replace: DOMException:Hierarchy Request Error
xml attr root append: DOMException:Hierarchy Request Error
xml attr root before: DOMException:Hierarchy Request Error
xml attr root beforeX: DOMException:Hierarchy Request Error
xml attr root replace: DOMException:Hierarchy Request Error
xml attr child append: DOMException:Hierarchy Request Error
xml attr child before: DOMException:Hierarchy Request Error
xml attr child beforeX: DOMException:Hierarchy Request Error
xml attr child replace: DOMException:Hierarchy Request Error
xml doctype doc append: DOMException:Hierarchy Request Error
xml doctype doc before: DOMException:Hierarchy Request Error
xml doctype doc beforeX: DOMException:Hierarchy Request Error
xml doctype doc replace: DOMException:Hierarchy Request Error
xml doctype elem append: DOMException:Hierarchy Request Error
xml doctype elem before: DOMException:Hierarchy Request Error
xml doctype elem beforeX: DOMException:Hierarchy Request Error
xml doctype elem replace: DOMException:Hierarchy Request Error
xml doctype frag append: DOMException:Hierarchy Request Error
xml doctype frag before: DOMException:Hierarchy Request Error
xml doctype frag beforeX: DOMException:Hierarchy Request Error
xml doctype frag replace: DOMException:Hierarchy Request Error
xml doctype frag2 append: DOMException:Hierarchy Request Error
xml doctype frag2 before: DOMException:Hierarchy Request Error
xml doctype frag2 beforeX: DOMException:Hierarchy Request Error
xml doctype frag2 replace: DOMException:Hierarchy Request Error
xml doctype fragt append: DOMException:Hierarchy Request Error
xml doctype fragt before: DOMException:Hierarchy Request Error
xml doctype fragt beforeX: DOMException:Hierarchy Request Error
xml doctype fragt replace: DOMException:Hierarchy Request Error
xml doctype text append: DOMException:Hierarchy Request Error
xml doctype text before: DOMException:Hierarchy Request Error
xml doctype text beforeX: DOMException:Hierarchy Request Error
xml doctype text replace: DOMException:Hierarchy Request Error
xml doctype cdata append: DOMException:Hierarchy Request Error
xml doctype cdata before: DOMException:Hierarchy Request Error
xml doctype cdata beforeX: DOMException:Hierarchy Request Error
xml doctype cdata replace: DOMException:Hierarchy Request Error
xml doctype comment append: DOMException:Hierarchy Request Error
xml doctype comment before: DOMException:Hierarchy Request Error
xml doctype comment beforeX: DOMException:Hierarchy Request Error
xml doctype comment replace: DOMException:Hierarchy Request Error
xml doctype pi append: DOMException:Hierarchy Request Error
xml doctype pi before: DOMException:Hierarchy Request Error
xml doctype pi beforeX: DOMException:Hierarchy Request Error
xml doctype pi replace: DOMException:Hierarchy Request Error
xml doctype attr append: DOMException:Hierarchy Request Error
xml doctype attr before: DOMException:Hierarchy Request Error
xml doctype attr beforeX: DOMException:Hierarchy Request Error
xml doctype attr replace: DOMException:Hierarchy Request Error
xml doctype doctype append: DOMException:Hierarchy Request Error
xml doctype doctype before: DOMException:Hierarchy Request Error
xml doctype doctype beforeX: DOMException:Hierarchy Request Error
xml doctype doctype replace: DOMException:Hierarchy Request Error
xml doctype root append: DOMException:Hierarchy Request Error
xml doctype root before: DOMException:Hierarchy Request Error
xml doctype root beforeX: DOMException:Hierarchy Request Error
xml doctype root replace: DOMException:Hierarchy Request Error
xml doctype child append: DOMException:Hierarchy Request Error
xml doctype child before: DOMException:Hierarchy Request Error
xml doctype child beforeX: DOMException:Hierarchy Request Error
xml doctype child replace: DOMException:Hierarchy Request Error
xml root doc append: DOMException:Hierarchy Request Error
xml root doc before: DOMException:Hierarchy Request Error
xml root doc beforeX: DOMException:Not Found Error
xml root doc replace: DOMException:Hierarchy Request Error
xml root elem append: ok
xml root elem before: ok
xml root elem beforeX: DOMException:Not Found Error
xml root elem replace: ok
xml root frag append: ok
xml root frag before: ok
xml root frag beforeX: DOMException:Not Found Error
xml root frag replace: ok
xml root frag2 append: ok
xml root frag2 before: ok
xml root frag2 beforeX: DOMException:Not Found Error
xml root frag2 replace: ok
xml root fragt append: ok
xml root fragt before: ok
xml root fragt beforeX: DOMException:Not Found Error
xml root fragt replace: ok
xml root text append: ok
xml root text before: ok
xml root text beforeX: DOMException:Not Found Error
xml root text replace: ok
xml root cdata append: ok
xml root cdata before: ok
xml root cdata beforeX: DOMException:Not Found Error
xml root cdata replace: ok
xml root comment append: ok
xml root comment before: ok
xml root comment beforeX: DOMException:Not Found Error
xml root comment replace: ok
xml root pi append: ok
xml root pi before: ok
xml root pi beforeX: DOMException:Not Found Error
xml root pi replace: ok
xml root attr append: DOMException:Hierarchy Request Error
xml root attr before: DOMException:Hierarchy Request Error
xml root attr beforeX: DOMException:Not Found Error
xml root attr replace: DOMException:Hierarchy Request Error
xml root doctype append: DOMException:Cannot insert a document type into anything other than a document
xml root doctype before: DOMException:Cannot insert a document type into anything other than a document
xml root doctype beforeX: DOMException:Not Found Error
xml root doctype replace: DOMException:Cannot insert a document type into anything other than a document
xml root root append: DOMException:Hierarchy Request Error
xml root root before: DOMException:Hierarchy Request Error
xml root root beforeX: DOMException:Not Found Error
xml root root replace: DOMException:Hierarchy Request Error
xml root child append: ok
xml root child before: ok
xml root child beforeX: DOMException:Not Found Error
xml root child replace: ok
xml child doc append: DOMException:Hierarchy Request Error
xml child doc before: DOMException:Hierarchy Request Error
xml child doc beforeX: DOMException:Not Found Error
xml child doc replace: DOMException:Hierarchy Request Error
xml child elem append: ok
xml child elem before: ok
xml child elem beforeX: DOMException:Not Found Error
xml child elem replace: DOMException:Not Found Error
xml child frag append: ok
xml child frag before: ok
xml child frag beforeX: DOMException:Not Found Error
xml child frag replace: DOMException:Not Found Error
xml child frag2 append: ok
xml child frag2 before: ok
xml child frag2 beforeX: DOMException:Not Found Error
xml child frag2 replace: DOMException:Not Found Error
xml child fragt append: ok
xml child fragt before: ok
xml child fragt beforeX: DOMException:Not Found Error
xml child fragt replace: DOMException:Not Found Error
xml child text append: ok
xml child text before: ok
xml child text beforeX: DOMException:Not Found Error
xml child text replace: DOMException:Not Found Error
xml child cdata append: ok
xml child cdata before: ok
xml child cdata beforeX: DOMException:Not Found Error
xml child cdata replace: DOMException:Not Found Error
xml child comment append: ok
xml child comment before: ok
xml child comment beforeX: DOMException:Not Found Error
xml child comment replace: DOMException:Not Found Error
xml child pi append: ok
xml child pi before: ok
xml child pi beforeX: DOMException:Not Found Error
xml child pi replace: DOMException:Not Found Error
xml child attr append: DOMException:Hierarchy Request Error
xml child attr before: DOMException:Hierarchy Request Error
xml child attr beforeX: DOMException:Not Found Error
xml child attr replace: DOMException:Not Found Error
xml child doctype append: DOMException:Cannot insert a document type into anything other than a document
xml child doctype before: DOMException:Cannot insert a document type into anything other than a document
xml child doctype beforeX: DOMException:Not Found Error
xml child doctype replace: DOMException:Not Found Error
xml child root append: DOMException:Hierarchy Request Error
xml child root before: DOMException:Hierarchy Request Error
xml child root beforeX: DOMException:Not Found Error
xml child root replace: DOMException:Hierarchy Request Error
xml child child append: DOMException:Hierarchy Request Error
xml child child before: DOMException:Hierarchy Request Error
xml child child beforeX: DOMException:Not Found Error
xml child child replace: DOMException:Hierarchy Request Error
html doc doc append: DOMException:Hierarchy Request Error
html doc doc before: DOMException:Hierarchy Request Error
html doc doc beforeX: DOMException:Not Found Error
html doc doc replace: DOMException:Hierarchy Request Error
html doc elem append: DOMException:Cannot have more than one element child in a document
html doc elem before: DOMException:Cannot have more than one element child in a document
html doc elem beforeX: DOMException:Not Found Error
html doc elem replace: DOMException:Cannot have more than one element child in a document
html doc frag append: ok
html doc frag before: ok
html doc frag beforeX: DOMException:Not Found Error
html doc frag replace: ok
html doc frag2 append: DOMException:Cannot have more than one element child in a document
html doc frag2 before: DOMException:Cannot have more than one element child in a document
html doc frag2 beforeX: DOMException:Not Found Error
html doc frag2 replace: DOMException:Cannot have more than one element child in a document
html doc fragt append: DOMException:Cannot insert text as a child of a document
html doc fragt before: DOMException:Cannot insert text as a child of a document
html doc fragt beforeX: DOMException:Not Found Error
html doc fragt replace: DOMException:Cannot insert text as a child of a document
html doc text append: DOMException:Cannot insert text as a child of a document
html doc text before: DOMException:Cannot insert text as a child of a document
html doc text beforeX: DOMException:Not Found Error
html doc text replace: DOMException:Cannot insert text as a child of a document
html doc cdata append: ok
html doc cdata before: ok
html doc cdata beforeX: DOMException:Not Found Error
html doc comment append: ok
html doc comment before: ok
html doc comment beforeX: DOMException:Not Found Error
html doc pi append: ok
html doc pi before: ok
html doc pi beforeX: DOMException:Not Found Error
html doc attr append: DOMException:Hierarchy Request Error
html doc attr before: DOMException:Hierarchy Request Error
html doc attr beforeX: DOMException:Not Found Error
html doc attr replace: DOMException:Hierarchy Request Error
html doc doctype append: DOMException:Cannot have more than one document type
html doc doctype before: DOMException:Cannot have more than one document type
html doc doctype beforeX: DOMException:Not Found Error
html doc doctype replace: ok
html doc root append: DOMException:Cannot have more than one element child in a document
html doc root before: DOMException:Cannot have more than one element child in a document
html doc root beforeX: DOMException:Not Found Error
html doc root replace: DOMException:Cannot have more than one element child in a document
html doc child append: DOMException:Cannot have more than one element child in a document
html doc child before: DOMException:Cannot have more than one element child in a document
html doc child beforeX: DOMException:Not Found Error
html doc child replace: DOMException:Cannot have more than one element child in a document
html elem doc append: DOMException:Hierarchy Request Error
html elem doc before: DOMException:Hierarchy Request Error
html elem doc beforeX: DOMException:Not Found Error
html elem doc replace: DOMException:Not Found Error
html elem elem append: ok
html elem elem before: ok
html elem elem beforeX: DOMException:Not Found Error
html elem elem replace: DOMException:Not Found Error
html elem frag append: ok
html elem frag before: ok
html elem frag beforeX: DOMException:Not Found Error
html elem frag replace: DOMException:Not Found Error
html elem frag2 append: ok
html elem frag2 before: ok
html elem frag2 beforeX: DOMException:Not Found Error
html elem frag2 replace: DOMException:Not Found Error
html elem fragt append: ok
html elem fragt before: ok
html elem fragt beforeX: DOMException:Not Found Error
html elem fragt replace: DOMException:Not Found Error
html elem text append: ok
html elem text before: ok
html elem text beforeX: DOMException:Not Found Error
html elem text replace: DOMException:Not Found Error
html elem cdata append: ok
html elem cdata before: ok
html elem cdata beforeX: DOMException:Not Found Error
html elem cdata replace: DOMException:Not Found Error
html elem comment append: ok
html elem comment before: ok
html elem comment beforeX: DOMException:Not Found Error
html elem comment replace: DOMException:Not Found Error
html elem pi append: ok
html elem pi before: ok
html elem pi beforeX: DOMException:Not Found Error
html elem pi replace: DOMException:Not Found Error
html elem attr append: DOMException:Hierarchy Request Error
html elem attr before: DOMException:Hierarchy Request Error
html elem attr beforeX: DOMException:Not Found Error
html elem attr replace: DOMException:Not Found Error
html elem doctype append: DOMException:Cannot insert a document type into anything other than a document
html elem doctype before: DOMException:Cannot insert a document type into anything other than a document
html elem doctype beforeX: DOMException:Not Found Error
html elem doctype replace: DOMException:Not Found Error
html elem root append: ok
html elem root before: ok
html elem root beforeX: DOMException:Not Found Error
html elem root replace: DOMException:Not Found Error
html elem child append: ok
html elem child before: ok
html elem child beforeX: DOMException:Not Found Error
html elem child replace: DOMException:Not Found Error
html frag doc append: DOMException:Hierarchy Request Error
html frag doc before: DOMException:Hierarchy Request Error
html frag doc beforeX: DOMException:Not Found Error
html frag doc replace: DOMException:Not Found Error
html frag elem append: ok
html frag elem before: ok
html frag elem beforeX: DOMException:Not Found Error
html frag elem replace: DOMException:Not Found Error
html frag frag append: ok
html frag frag before: ok
html frag frag beforeX: DOMException:Not Found Error
html frag frag replace: DOMException:Not Found Error
html frag frag2 append: ok
html frag frag2 before: ok
html frag frag2 beforeX: DOMException:Not Found Error
html frag frag2 replace: DOMException:Not Found Error
html frag fragt append: ok
html frag fragt before: ok
html frag fragt beforeX: DOMException:Not Found Error
html frag fragt replace: DOMException:Not Found Error
html frag text append: ok
html frag text before: ok
html frag text beforeX: DOMException:Not Found Error
html frag text replace: DOMException:Not Found Error
html frag cdata append: ok
html frag cdata before: ok
html frag cdata beforeX: DOMException:Not Found Error
html frag cdata replace: DOMException:Not Found Error
html frag comment append: ok
html frag comment before: ok
html frag comment beforeX: DOMException:Not Found Error
html frag comment replace: DOMException:Not Found Error
html frag pi append: ok
html frag pi before: ok
html frag pi beforeX: DOMException:Not Found Error
html frag pi replace: DOMException:Not Found Error
html frag attr append: DOMException:Hierarchy Request Error
html frag attr before: DOMException:Hierarchy Request Error
html frag attr beforeX: DOMException:Not Found Error
html frag attr replace: DOMException:Not Found Error
html frag doctype append: DOMException:Cannot insert a document type into anything other than a document
html frag doctype before: DOMException:Cannot insert a document type into anything other than a document
html frag doctype beforeX: DOMException:Not Found Error
html frag doctype replace: DOMException:Not Found Error
html frag root append: ok
html frag root before: ok
html frag root beforeX: DOMException:Not Found Error
html frag root replace: DOMException:Not Found Error
html frag child append: ok
html frag child before: ok
html frag child beforeX: DOMException:Not Found Error
html frag child replace: DOMException:Not Found Error
html frag2 doc append: DOMException:Hierarchy Request Error
html frag2 doc before: DOMException:Hierarchy Request Error
html frag2 doc beforeX: DOMException:Not Found Error
html frag2 doc replace: DOMException:Hierarchy Request Error
html frag2 elem append: ok
html frag2 elem before: ok
html frag2 elem beforeX: DOMException:Not Found Error
html frag2 elem replace: ok
html frag2 frag append: ok
html frag2 frag before: ok
html frag2 frag beforeX: DOMException:Not Found Error
html frag2 frag replace: ok
html frag2 frag2 append: ok
html frag2 frag2 before: ok
html frag2 frag2 beforeX: DOMException:Not Found Error
html frag2 frag2 replace: ok
html frag2 fragt append: ok
html frag2 fragt before: ok
html frag2 fragt beforeX: DOMException:Not Found Error
html frag2 fragt replace: ok
html frag2 text append: ok
html frag2 text before: ok
html frag2 text beforeX: DOMException:Not Found Error
html frag2 text replace: ok
html frag2 cdata append: ok
html frag2 cdata before: ok
html frag2 cdata beforeX: DOMException:Not Found Error
html frag2 cdata replace: ok
html frag2 comment append: ok
html frag2 comment before: ok
html frag2 comment beforeX: DOMException:Not Found Error
html frag2 comment replace: ok
html frag2 pi append: ok
html frag2 pi before: ok
html frag2 pi beforeX: DOMException:Not Found Error
html frag2 pi replace: ok
html frag2 attr append: DOMException:Hierarchy Request Error
html frag2 attr before: DOMException:Hierarchy Request Error
html frag2 attr beforeX: DOMException:Not Found Error
html frag2 attr replace: DOMException:Hierarchy Request Error
html frag2 doctype append: DOMException:Cannot insert a document type into anything other than a document
html frag2 doctype before: DOMException:Cannot insert a document type into anything other than a document
html frag2 doctype beforeX: DOMException:Not Found Error
html frag2 doctype replace: DOMException:Cannot insert a document type into anything other than a document
html frag2 root append: ok
html frag2 root before: ok
html frag2 root beforeX: DOMException:Not Found Error
html frag2 root replace: ok
html frag2 child append: ok
html frag2 child before: ok
html frag2 child beforeX: DOMException:Not Found Error
html frag2 child replace: ok
html fragt doc append: DOMException:Hierarchy Request Error
html fragt doc before: DOMException:Hierarchy Request Error
html fragt doc beforeX: DOMException:Not Found Error
html fragt doc replace: DOMException:Hierarchy Request Error
html fragt elem append: ok
html fragt elem before: ok
html fragt elem beforeX: DOMException:Not Found Error
html fragt elem replace: ok
html fragt frag append: ok
html fragt frag before: ok
html fragt frag beforeX: DOMException:Not Found Error
html fragt frag replace: ok
html fragt frag2 append: ok
html fragt frag2 before: ok
html fragt frag2 beforeX: DOMException:Not Found Error
html fragt frag2 replace: ok
html fragt fragt append: ok
html fragt fragt before: ok
html fragt fragt beforeX: DOMException:Not Found Error
html fragt fragt replace: ok
html fragt text append: ok
html fragt text before: ok
html fragt text beforeX: DOMException:Not Found Error
html fragt text replace: ok
html fragt cdata append: ok
html fragt cdata before: ok
html fragt cdata beforeX: DOMException:Not Found Error
html fragt cdata replace: ok
html fragt comment append: ok
html fragt comment before: ok
html fragt comment beforeX: DOMException:Not Found Error
html fragt comment replace: ok
html fragt pi append: ok
html fragt pi before: ok
html fragt pi beforeX: DOMException:Not Found Error
html fragt pi replace: ok
html fragt attr append: DOMException:Hierarchy Request Error
html fragt attr before: DOMException:Hierarchy Request Error
html fragt attr beforeX: DOMException:Not Found Error
html fragt attr replace: DOMException:Hierarchy Request Error
html fragt doctype append: DOMException:Cannot insert a document type into anything other than a document
html fragt doctype before: DOMException:Cannot insert a document type into anything other than a document
html fragt doctype beforeX: DOMException:Not Found Error
html fragt doctype replace: DOMException:Cannot insert a document type into anything other than a document
html fragt root append: ok
html fragt root before: ok
html fragt root beforeX: DOMException:Not Found Error
html fragt root replace: ok
html fragt child append: ok
html fragt child before: ok
html fragt child beforeX: DOMException:Not Found Error
html fragt child replace: ok
html text doc append: DOMException:Hierarchy Request Error
html text doc before: DOMException:Hierarchy Request Error
html text doc beforeX: DOMException:Hierarchy Request Error
html text doc replace: DOMException:Hierarchy Request Error
html text elem append: DOMException:Hierarchy Request Error
html text elem before: DOMException:Hierarchy Request Error
html text elem beforeX: DOMException:Hierarchy Request Error
html text elem replace: DOMException:Hierarchy Request Error
html text frag append: DOMException:Hierarchy Request Error
html text frag before: DOMException:Hierarchy Request Error
html text frag beforeX: DOMException:Hierarchy Request Error
html text frag replace: DOMException:Hierarchy Request Error
html text frag2 append: DOMException:Hierarchy Request Error
html text frag2 before: DOMException:Hierarchy Request Error
html text frag2 beforeX: DOMException:Hierarchy Request Error
html text frag2 replace: DOMException:Hierarchy Request Error
html text fragt append: DOMException:Hierarchy Request Error
html text fragt before: DOMException:Hierarchy Request Error
html text fragt beforeX: DOMException:Hierarchy Request Error
html text fragt replace: DOMException:Hierarchy Request Error
html text text append: DOMException:Hierarchy Request Error
html text text before: DOMException:Hierarchy Request Error
html text text beforeX: DOMException:Hierarchy Request Error
html text text replace: DOMException:Hierarchy Request Error
html text cdata append: DOMException:Hierarchy Request Error
html text cdata before: DOMException:Hierarchy Request Error
html text cdata beforeX: DOMException:Hierarchy Request Error
html text cdata replace: DOMException:Hierarchy Request Error
html text comment append: DOMException:Hierarchy Request Error
html text comment before: DOMException:Hierarchy Request Error
html text comment beforeX: DOMException:Hierarchy Request Error
html text comment replace: DOMException:Hierarchy Request Error
html text pi append: DOMException:Hierarchy Request Error
html text pi before: DOMException:Hierarchy Request Error
html text pi beforeX: DOMException:Hierarchy Request Error
html text pi replace: DOMException:Hierarchy Request Error
html text attr append: DOMException:Hierarchy Request Error
html text attr before: DOMException:Hierarchy Request Error
html text attr beforeX: DOMException:Hierarchy Request Error
html text attr replace: DOMException:Hierarchy Request Error
html text doctype append: DOMException:Hierarchy Request Error
html text doctype before: DOMException:Hierarchy Request Error
html text doctype beforeX: DOMException:Hierarchy Request Error
html text doctype replace: DOMException:Hierarchy Request Error
html text root append: DOMException:Hierarchy Request Error
html text root before: DOMException:Hierarchy Request Error
html text root beforeX: DOMException:Hierarchy Request Error
html text root replace: DOMException:Hierarchy Request Error
html text child append: DOMException:Hierarchy Request Error
html text child before: DOMException:Hierarchy Request Error
html text child beforeX: DOMException:Hierarchy Request Error
html text child replace: DOMException:Hierarchy Request Error
html cdata doc append: DOMException:Hierarchy Request Error
html cdata doc before: DOMException:Hierarchy Request Error
html cdata doc beforeX: DOMException:Hierarchy Request Error
html cdata doc replace: DOMException:Hierarchy Request Error
html cdata elem append: DOMException:Hierarchy Request Error
html cdata elem before: DOMException:Hierarchy Request Error
html cdata elem beforeX: DOMException:Hierarchy Request Error
html cdata elem replace: DOMException:Hierarchy Request Error
html cdata frag append: DOMException:Hierarchy Request Error
html cdata frag before: DOMException:Hierarchy Request Error
html cdata frag beforeX: DOMException:Hierarchy Request Error
html cdata frag replace: DOMException:Hierarchy Request Error
html cdata frag2 append: DOMException:Hierarchy Request Error
html cdata frag2 before: DOMException:Hierarchy Request Error
html cdata frag2 beforeX: DOMException:Hierarchy Request Error
html cdata frag2 replace: DOMException:Hierarchy Request Error
html cdata fragt append: DOMException:Hierarchy Request Error
html cdata fragt before: DOMException:Hierarchy Request Error
html cdata fragt beforeX: DOMException:Hierarchy Request Error
html cdata fragt replace: DOMException:Hierarchy Request Error
html cdata text append: DOMException:Hierarchy Request Error
html cdata text before: DOMException:Hierarchy Request Error
html cdata text beforeX: DOMException:Hierarchy Request Error
html cdata text replace: DOMException:Hierarchy Request Error
html cdata cdata append: DOMException:Hierarchy Request Error
html cdata cdata before: DOMException:Hierarchy Request Error
html cdata cdata beforeX: DOMException:Hierarchy Request Error
html cdata cdata replace: DOMException:Hierarchy Request Error
html cdata comment append: DOMException:Hierarchy Request Error
html cdata comment before: DOMException:Hierarchy Request Error
html cdata comment beforeX: DOMException:Hierarchy Request Error
html cdata comment replace: DOMException:Hierarchy Request Error
html cdata pi append: DOMException:Hierarchy Request Error
html cdata pi before: DOMException:Hierarchy Request Error
html cdata pi beforeX: DOMException:Hierarchy Request Error
html cdata pi replace: DOMException:Hierarchy Request Error
html cdata attr append: DOMException:Hierarchy Request Error
html cdata attr before: DOMException:Hierarchy Request Error
html cdata attr beforeX: DOMException:Hierarchy Request Error
html cdata attr replace: DOMException:Hierarchy Request Error
html cdata doctype append: DOMException:Hierarchy Request Error
html cdata doctype before: DOMException:Hierarchy Request Error
html cdata doctype beforeX: DOMException:Hierarchy Request Error
html cdata doctype replace: DOMException:Hierarchy Request Error
html cdata root append: DOMException:Hierarchy Request Error
html cdata root before: DOMException:Hierarchy Request Error
html cdata root beforeX: DOMException:Hierarchy Request Error
html cdata root replace: DOMException:Hierarchy Request Error
html cdata child append: DOMException:Hierarchy Request Error
html cdata child before: DOMException:Hierarchy Request Error
html cdata child beforeX: DOMException:Hierarchy Request Error
html cdata child replace: DOMException:Hierarchy Request Error
html comment doc append: DOMException:Hierarchy Request Error
html comment doc before: DOMException:Hierarchy Request Error
html comment doc beforeX: DOMException:Hierarchy Request Error
html comment doc replace: DOMException:Hierarchy Request Error
html comment elem append: DOMException:Hierarchy Request Error
html comment elem before: DOMException:Hierarchy Request Error
html comment elem beforeX: DOMException:Hierarchy Request Error
html comment elem replace: DOMException:Hierarchy Request Error
html comment frag append: DOMException:Hierarchy Request Error
html comment frag before: DOMException:Hierarchy Request Error
html comment frag beforeX: DOMException:Hierarchy Request Error
html comment frag replace: DOMException:Hierarchy Request Error
html comment frag2 append: DOMException:Hierarchy Request Error
html comment frag2 before: DOMException:Hierarchy Request Error
html comment frag2 beforeX: DOMException:Hierarchy Request Error
html comment frag2 replace: DOMException:Hierarchy Request Error
html comment fragt append: DOMException:Hierarchy Request Error
html comment fragt before: DOMException:Hierarchy Request Error
html comment fragt beforeX: DOMException:Hierarchy Request Error
html comment fragt replace: DOMException:Hierarchy Request Error
html comment text append: DOMException:Hierarchy Request Error
html comment text before: DOMException:Hierarchy Request Error
html comment text beforeX: DOMException:Hierarchy Request Error
html comment text replace: DOMException:Hierarchy Request Error
html comment cdata append: DOMException:Hierarchy Request Error
html comment cdata before: DOMException:Hierarchy Request Error
html comment cdata beforeX: DOMException:Hierarchy Request Error
html comment cdata replace: DOMException:Hierarchy Request Error
html comment comment append: DOMException:Hierarchy Request Error
html comment comment before: DOMException:Hierarchy Request Error
html comment comment beforeX: DOMException:Hierarchy Request Error
html comment comment replace: DOMException:Hierarchy Request Error
html comment pi append: DOMException:Hierarchy Request Error
html comment pi before: DOMException:Hierarchy Request Error
html comment pi beforeX: DOMException:Hierarchy Request Error
html comment pi replace: DOMException:Hierarchy Request Error
html comment attr append: DOMException:Hierarchy Request Error
html comment attr before: DOMException:Hierarchy Request Error
html comment attr beforeX: DOMException:Hierarchy Request Error
html comment attr replace: DOMException:Hierarchy Request Error
html comment doctype append: DOMException:Hierarchy Request Error
html comment doctype before: DOMException:Hierarchy Request Error
html comment doctype beforeX: DOMException:Hierarchy Request Error
html comment doctype replace: DOMException:Hierarchy Request Error
html comment root append: DOMException:Hierarchy Request Error
html comment root before: DOMException:Hierarchy Request Error
html comment root beforeX: DOMException:Hierarchy Request Error
html comment root replace: DOMException:Hierarchy Request Error
html comment child append: DOMException:Hierarchy Request Error
html comment child before: DOMException:Hierarchy Request Error
html comment child beforeX: DOMException:Hierarchy Request Error
html comment child replace: DOMException:Hierarchy Request Error
html pi doc append: DOMException:Hierarchy Request Error
html pi doc before: DOMException:Hierarchy Request Error
html pi doc beforeX: DOMException:Hierarchy Request Error
html pi doc replace: DOMException:Hierarchy Request Error
html pi elem append: DOMException:Hierarchy Request Error
html pi elem before: DOMException:Hierarchy Request Error
html pi elem beforeX: DOMException:Hierarchy Request Error
html pi elem replace: DOMException:Hierarchy Request Error
html pi frag append: DOMException:Hierarchy Request Error
html pi frag before: DOMException:Hierarchy Request Error
html pi frag beforeX: DOMException:Hierarchy Request Error
html pi frag replace: DOMException:Hierarchy Request Error
html pi frag2 append: DOMException:Hierarchy Request Error
html pi frag2 before: DOMException:Hierarchy Request Error
html pi frag2 beforeX: DOMException:Hierarchy Request Error
html pi frag2 replace: DOMException:Hierarchy Request Error
html pi fragt append: DOMException:Hierarchy Request Error
html pi fragt before: DOMException:Hierarchy Request Error
html pi fragt beforeX: DOMException:Hierarchy Request Error
html pi fragt replace: DOMException:Hierarchy Request Error
html pi text append: DOMException:Hierarchy Request Error
html pi text before: DOMException:Hierarchy Request Error
html pi text beforeX: DOMException:Hierarchy Request Error
html pi text replace: DOMException:Hierarchy Request Error
html pi cdata append: DOMException:Hierarchy Request Error
html pi cdata before: DOMException:Hierarchy Request Error
html pi cdata beforeX: DOMException:Hierarchy Request Error
html pi cdata replace: DOMException:Hierarchy Request Error
html pi comment append: DOMException:Hierarchy Request Error
html pi comment before: DOMException:Hierarchy Request Error
html pi comment beforeX: DOMException:Hierarchy Request Error
html pi comment replace: DOMException:Hierarchy Request Error
html pi pi append: DOMException:Hierarchy Request Error
html pi pi before: DOMException:Hierarchy Request Error
html pi pi beforeX: DOMException:Hierarchy Request Error
html pi pi replace: DOMException:Hierarchy Request Error
html pi attr append: DOMException:Hierarchy Request Error
html pi attr before: DOMException:Hierarchy Request Error
html pi attr beforeX: DOMException:Hierarchy Request Error
html pi attr replace: DOMException:Hierarchy Request Error
html pi doctype append: DOMException:Hierarchy Request Error
html pi doctype before: DOMException:Hierarchy Request Error
html pi doctype beforeX: DOMException:Hierarchy Request Error
html pi doctype replace: DOMException:Hierarchy Request Error
html pi root append: DOMException:Hierarchy Request Error
html pi root before: DOMException:Hierarchy Request Error
html pi root beforeX: DOMException:Hierarchy Request Error
html pi root replace: DOMException:Hierarchy Request Error
html pi child append: DOMException:Hierarchy Request Error
html pi child before: DOMException:Hierarchy Request Error
html pi child beforeX: DOMException:Hierarchy Request Error
html pi child replace: DOMException:Hierarchy Request Error
html attr doc append: DOMException:Hierarchy Request Error
html attr doc before: DOMException:Hierarchy Request Error
html attr doc beforeX: DOMException:Hierarchy Request Error
html attr doc replace: DOMException:Hierarchy Request Error
html attr elem append: DOMException:Hierarchy Request Error
html attr elem before: DOMException:Hierarchy Request Error
html attr elem beforeX: DOMException:Hierarchy Request Error
html attr elem replace: DOMException:Hierarchy Request Error
html attr frag append: DOMException:Hierarchy Request Error
html attr frag before: DOMException:Hierarchy Request Error
html attr frag beforeX: DOMException:Hierarchy Request Error
html attr frag replace: DOMException:Hierarchy Request Error
html attr frag2 append: DOMException:Hierarchy Request Error
html attr frag2 before: DOMException:Hierarchy Request Error
html attr frag2 beforeX: DOMException:Hierarchy Request Error
html attr frag2 replace: DOMException:Hierarchy Request Error
html attr fragt append: DOMException:Hierarchy Request Error
html attr fragt before: DOMException:Hierarchy Request Error
html attr fragt beforeX: DOMException:Hierarchy Request Error
html attr fragt replace: DOMException:Hierarchy Request Error
html attr text append: DOMException:Hierarchy Request Error
html attr text before: DOMException:Hierarchy Request Error
html attr text beforeX: DOMException:Hierarchy Request Error
html attr text replace: DOMException:Hierarchy Request Error
html attr cdata append: DOMException:Hierarchy Request Error
html attr cdata before: DOMException:Hierarchy Request Error
html attr cdata beforeX: DOMException:Hierarchy Request Error
html attr cdata replace: DOMException:Hierarchy Request Error
html attr comment append: DOMException:Hierarchy Request Error
html attr comment before: DOMException:Hierarchy Request Error
html attr comment beforeX: DOMException:Hierarchy Request Error
html attr comment replace: DOMException:Hierarchy Request Error
html attr pi append: DOMException:Hierarchy Request Error
html attr pi before: DOMException:Hierarchy Request Error
html attr pi beforeX: DOMException:Hierarchy Request Error
html attr pi replace: DOMException:Hierarchy Request Error
html attr attr append: DOMException:Hierarchy Request Error
html attr attr before: DOMException:Hierarchy Request Error
html attr attr beforeX: DOMException:Hierarchy Request Error
html attr attr replace: DOMException:Hierarchy Request Error
html attr doctype append: DOMException:Hierarchy Request Error
html attr doctype before: DOMException:Hierarchy Request Error
html attr doctype beforeX: DOMException:Hierarchy Request Error
html attr doctype replace: DOMException:Hierarchy Request Error
html attr root append: DOMException:Hierarchy Request Error
html attr root before: DOMException:Hierarchy Request Error
html attr root beforeX: DOMException:Hierarchy Request Error
html attr root replace: DOMException:Hierarchy Request Error
html attr child append: DOMException:Hierarchy Request Error
html attr child before: DOMException:Hierarchy Request Error
html attr child beforeX: DOMException:Hierarchy Request Error
html attr child replace: DOMException:Hierarchy Request Error
html doctype doc append: DOMException:Hierarchy Request Error
html doctype doc before: DOMException:Hierarchy Request Error
html doctype doc beforeX: DOMException:Hierarchy Request Error
html doctype doc replace: DOMException:Hierarchy Request Error
html doctype elem append: DOMException:Hierarchy Request Error
html doctype elem before: DOMException:Hierarchy Request Error
html doctype elem beforeX: DOMException:Hierarchy Request Error
html doctype elem replace: DOMException:Hierarchy Request Error
html doctype frag append: DOMException:Hierarchy Request Error
html doctype frag before: DOMException:Hierarchy Request Error
html doctype frag beforeX: DOMException:Hierarchy Request Error
html doctype frag replace: DOMException:Hierarchy Request Error
html doctype frag2 append: DOMException:Hierarchy Request Error
html doctype frag2 before: DOMException:Hierarchy Request Error
html doctype frag2 beforeX: DOMException:Hierarchy Request Error
html doctype frag2 replace: DOMException:Hierarchy Request Error
html doctype fragt append: DOMException:Hierarchy Request Error
html doctype fragt before: DOMException:Hierarchy Request Error
html doctype fragt beforeX: DOMException:Hierarchy Request Error
html doctype fragt replace: DOMException:Hierarchy Request Error
html doctype text append: DOMException:Hierarchy Request Error
html doctype text before: DOMException:Hierarchy Request Error
html doctype text beforeX: DOMException:Hierarchy Request Error
html doctype text replace: DOMException:Hierarchy Request Error
html doctype cdata append: DOMException:Hierarchy Request Error
html doctype cdata before: DOMException:Hierarchy Request Error
html doctype cdata beforeX: DOMException:Hierarchy Request Error
html doctype cdata replace: DOMException:Hierarchy Request Error
html doctype comment append: DOMException:Hierarchy Request Error
html doctype comment before: DOMException:Hierarchy Request Error
html doctype comment beforeX: DOMException:Hierarchy Request Error
html doctype comment replace: DOMException:Hierarchy Request Error
html doctype pi append: DOMException:Hierarchy Request Error
html doctype pi before: DOMException:Hierarchy Request Error
html doctype pi beforeX: DOMException:Hierarchy Request Error
html doctype pi replace: DOMException:Hierarchy Request Error
html doctype attr append: DOMException:Hierarchy Request Error
html doctype attr before: DOMException:Hierarchy Request Error
html doctype attr beforeX: DOMException:Hierarchy Request Error
html doctype attr replace: DOMException:Hierarchy Request Error
html doctype doctype append: DOMException:Hierarchy Request Error
html doctype doctype before: DOMException:Hierarchy Request Error
html doctype doctype beforeX: DOMException:Hierarchy Request Error
html doctype doctype replace: DOMException:Hierarchy Request Error
html doctype root append: DOMException:Hierarchy Request Error
html doctype root before: DOMException:Hierarchy Request Error
html doctype root beforeX: DOMException:Hierarchy Request Error
html doctype root replace: DOMException:Hierarchy Request Error
html doctype child append: DOMException:Hierarchy Request Error
html doctype child before: DOMException:Hierarchy Request Error
html doctype child beforeX: DOMException:Hierarchy Request Error
html doctype child replace: DOMException:Hierarchy Request Error
html root doc append: DOMException:Hierarchy Request Error
html root doc before: DOMException:Hierarchy Request Error
html root doc beforeX: DOMException:Not Found Error
html root doc replace: DOMException:Hierarchy Request Error
html root elem append: ok
html root elem before: ok
html root elem beforeX: DOMException:Not Found Error
html root elem replace: ok
html root frag append: ok
html root frag before: ok
html root frag beforeX: DOMException:Not Found Error
html root frag replace: ok
html root frag2 append: ok
html root frag2 before: ok
html root frag2 beforeX: DOMException:Not Found Error
html root frag2 replace: ok
html root fragt append: ok
html root fragt before: ok
html root fragt beforeX: DOMException:Not Found Error
html root fragt replace: ok
html root text append: ok
html root text before: ok
html root text beforeX: DOMException:Not Found Error
html root text replace: ok
html root cdata append: ok
html root cdata before: ok
html root cdata beforeX: DOMException:Not Found Error
html root cdata replace: ok
html root comment append: ok
html root comment before: ok
html root comment beforeX: DOMException:Not Found Error
html root comment replace: ok
html root pi append: ok
html root pi before: ok
html root pi beforeX: DOMException:Not Found Error
html root pi replace: ok
html root attr append: DOMException:Hierarchy Request Error
html root attr before: DOMException:Hierarchy Request Error
html root attr beforeX: DOMException:Not Found Error
html root attr replace: DOMException:Hierarchy Request Error
html root doctype append: DOMException:Cannot insert a document type into anything other than a document
html root doctype before: DOMException:Cannot insert a document type into anything other than a document
html root doctype beforeX: DOMException:Not Found Error
html root doctype replace: DOMException:Cannot insert a document type into anything other than a document
html root root append: DOMException:Hierarchy Request Error
html root root before: DOMException:Hierarchy Request Error
html root root beforeX: DOMException:Not Found Error
html root root replace: DOMException:Hierarchy Request Error
html root child append: ok
html root child before: ok
html root child beforeX: DOMException:Not Found Error
html root child replace: ok
html child doc append: DOMException:Hierarchy Request Error
html child doc before: DOMException:Hierarchy Request Error
html child doc beforeX: DOMException:Not Found Error
html child doc replace: DOMException:Hierarchy Request Error
html child elem append: ok
html child elem before: ok
html child elem beforeX: DOMException:Not Found Error
html child elem replace: DOMException:Not Found Error
html child frag append: ok
html child frag before: ok
html child frag beforeX: DOMException:Not Found Error
html child frag replace: DOMException:Not Found Error
html child frag2 append: ok
html child frag2 before: ok
html child frag2 beforeX: DOMException:Not Found Error
html child frag2 replace: DOMException:Not Found Error
html child fragt append: ok
html child fragt before: ok
html child fragt beforeX: DOMException:Not Found Error
html child fragt replace: DOMException:Not Found Error
html child text append: ok
html child text before: ok
html child text beforeX: DOMException:Not Found Error
html child text replace: DOMException:Not Found Error
html child cdata append: ok
html child cdata before: ok
html child cdata beforeX: DOMException:Not Found Error
html child cdata replace: DOMException:Not Found Error
html child comment append: ok
html child comment before: ok
html child comment beforeX: DOMException:Not Found Error
html child comment replace: DOMException:Not Found Error
html child pi append: ok
html child pi before: ok
html child pi beforeX: DOMException:Not Found Error
html child pi replace: DOMException:Not Found Error
html child attr append: DOMException:Hierarchy Request Error
html child attr before: DOMException:Hierarchy Request Error
html child attr beforeX: DOMException:Not Found Error
html child attr replace: DOMException:Not Found Error
html child doctype append: DOMException:Cannot insert a document type into anything other than a document
html child doctype before: DOMException:Cannot insert a document type into anything other than a document
html child doctype beforeX: DOMException:Not Found Error
html child doctype replace: DOMException:Not Found Error
html child root append: DOMException:Hierarchy Request Error
html child root before: DOMException:Hierarchy Request Error
html child root beforeX: DOMException:Not Found Error
html child root replace: DOMException:Hierarchy Request Error
html child child append: DOMException:Hierarchy Request Error
html child child before: DOMException:Hierarchy Request Error
html child child beforeX: DOMException:Not Found Error
html child child replace: DOMException:Hierarchy Request Error
