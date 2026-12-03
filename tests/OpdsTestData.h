#pragma once

#include <QByteArray>

// Feeds for OpdsTest, apart from it: moc trips over raw strings.
inline namespace opds_test_data {
// Shaped like Komga's: a series feed with a PSE stream, two downloads (a PDF first), a thumbnail,
// relative links, a "next" page and an OpenSearch description.
const QByteArray kFeed = R"(<?xml version="1.0" encoding="UTF-8"?>
<feed xmlns="http://www.w3.org/2005/Atom" xmlns:pse="http://vaemendis.net/opds-pse/ns">
  <id>series-1</id>
  <title>Saga</title>
  <link rel="next" href="?page=1" type="application/atom+xml;profile=opds-catalog;kind=acquisition"/>
  <link rel="search" href="/opds/v1.2/search" type="application/opensearchdescription+xml"/>
  <entry>
    <title>Saga #1</title>
    <id>book-1</id>
    <author><name>Brian K. Vaughan</name></author>
    <content type="text">The first issue.</content>
    <link rel="http://opds-spec.org/acquisition" href="/api/v1/books/1/file.pdf" type="application/pdf"/>
    <link rel="http://opds-spec.org/acquisition" href="/api/v1/books/1/file" type="application/vnd.comicbook+zip"/>
    <link rel="http://opds-spec.org/image/thumbnail" href="/api/v1/books/1/thumbnail" type="image/jpeg"/>
    <link rel="http://vaemendis.net/opds-pse/stream" type="image/jpeg" href="/api/v1/books/1/pages/{pageNumber}?zero_based=true" pse:count="42" pse:lastRead="5"/>
  </entry>
  <entry>
    <title>Volumes</title>
    <id>folder-1</id>
    <link rel="subsection" href="volumes" type="application/atom+xml;profile=opds-catalog;kind=navigation"/>
  </entry>
</feed>)";
const QByteArray kOpenSearch = R"(<OpenSearchDescription xmlns="http://a9.com/-/spec/opensearch/1.1/">
            <Url type="text/html" template="/web?q={searchTerms}"/>
            <Url type="application/atom+xml;profile=opds-catalog;kind=acquisition" template="/opds/v1.2/books?search={searchTerms}"/>
          </OpenSearchDescription>)";
}
