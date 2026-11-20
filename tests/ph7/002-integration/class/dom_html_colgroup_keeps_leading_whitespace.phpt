--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An open column group keeps the whitespace a text run starts with; the rest is fostered
--FILE--
<?php
foreach (["<table><colgroup> x<colgroup><table>", "<table><colgroup>x", "<table><colgroup>\n\t x y", "<table><colgroup>\n\nab\ncd", "<table><colgroup> \f x", "<table><colgroup>  <b>x", "<table><colgroup><col> x <col>", "<template><colgroup> x", "<template><col> x", "<table><colgroup> \0x", "<table><colgroup> é", "<table><colgroup><table>", "<table><colgroup><template> x</template> y"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false || strpos($str, 'token error') !== false) $errs[] = preg_replace('/^.*?(tree|token) error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $1:$2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", json_encode($d->saveHtml()), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<table><colgroup> x<colgroup><table>"
  "<!DOCTYPE html><html><head><\/head><body>x<table><colgroup> <\/colgroup><colgroup><\/colgroup><\/table><table><\/table><\/body><\/html>"
  characters-in-table-text 1:42-49|unexpected-token 1:52-56
"<table><colgroup>x"
  "<!DOCTYPE html><html><head><\/head><body>x<table><colgroup><\/colgroup><\/table><\/body><\/html>"
  
"<table><colgroup>\n\t x y"
  "<!DOCTYPE html><html><head><\/head><body>x y<table><colgroup>\n\t <\/colgroup><\/table><\/body><\/html>"
  
"<table><colgroup>\n\nab\ncd"
  "<!DOCTYPE html><html><head><\/head><body>ab\ncd<table><colgroup>\n\n<\/colgroup><\/table><\/body><\/html>"
  
"<table><colgroup> \f x"
  "<!DOCTYPE html><html><head><\/head><body>\f x<table><colgroup> <\/colgroup><\/table><\/body><\/html>"
  
"<table><colgroup>  <b>x"
  "<!DOCTYPE html><html><head><\/head><body><b>x<\/b><table><colgroup>  <\/colgroup><\/table><\/body><\/html>"
  
"<table><colgroup><col> x <col>"
  "<!DOCTYPE html><html><head><\/head><body>x <table><colgroup><col> <\/colgroup><colgroup><col><\/colgroup><\/table><\/body><\/html>"
  characters-in-table-text 1:48-50
"<template><colgroup> x"
  "<!DOCTYPE html><html><head><\/head><body><template><colgroup> <\/colgroup>x<\/template><\/body><\/html>"
  
"<template><col> x"
  "<!DOCTYPE html><html><head><\/head><body><template><col> <\/template><\/body><\/html>"
  
"<table><colgroup> \u0000x"
  "<!DOCTYPE html><html><head><\/head><body>x<table><colgroup> <\/colgroup><\/table><\/body><\/html>"
  
"<table><colgroup> \u00e9"
  "<!DOCTYPE html><html><head><\/head><body>\u00e9<table><colgroup> <\/colgroup><\/table><\/body><\/html>"
  
"<table><colgroup><table>"
  "<!DOCTYPE html><html><head><\/head><body><table><colgroup><\/colgroup><\/table><table><\/table><\/body><\/html>"
  unexpected-token 1:40-44
"<table><colgroup><template> x<\/template> y"
  "<!DOCTYPE html><html><head><\/head><body>y<table><colgroup><template> x<\/template> <\/colgroup><\/table><\/body><\/html>"
  
