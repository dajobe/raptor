<?xml version="1.0" encoding="utf-8"?>
<xsl:stylesheet version="1.0"
                xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
                xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#">
<xsl:output method="xml"/>
<xsl:template match="/">
<rdf:RDF>
<rdf:Description rdf:about="http://example.org/transform-02">
  <rdf:value>Triple from transform-02.xsl</rdf:value>
</rdf:Description>
</rdf:RDF>
</xsl:template>
</xsl:stylesheet>
