${#include "nav.h"}$

${void header(void) {}$
%[toggle_ignore]%
<!DOCTYPE html>
<html lang="en-ZA">
<head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <meta name="description" content="Ruan's personal website - under construction...">
    <title>Pysoft</title>
    <link rel="stylesheet" href="/site.css">
</head>
<body>
    <header id="header">
        <nav id="navbar">
        ${for (size_t i = 0; i < nav_links_count; ++i) {}$
            ${const NavLink link = nav_links[i];}$
            <a href="${printf(link.href);}$" ${if (link.id) printf("id=\"%s\"", link.id);}$>${printf(link.name);}$</a>
        ${}}$
        </nav>
    </header>
    <main>
%[toggle_ignore]%
${}}$

${void footer(void) {}$
%[toggle_ignore]%
    </main>
    <footer id="footer">
        <p>&copy; 2023&mdash;2025 <a href="https://pysoft.co.za">Ruan</a></p>
        <p>Some css from <a href="https://hastysite.h3rald.com">HastySite</a></p>
        <p>
            Website content licensed under the 
            <a href="https://creativecommons.org/licenses/by/4.0/">
                Creative Commons Attribution 4.0 International
            </a>
            license, unless otherwise specified.
        </p>

    </footer>
</body>
</html>
%[toggle_ignore]%
${}}$
