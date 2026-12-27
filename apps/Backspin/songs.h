// songs.h: the starter editions, written to PALM/Backspin on the first run. One file is one edition: "#name", then
// "year|artist|title|link|note" per line. The year is the song's first release, which is often not the date Spotify
// shows: that is the date of the album edition the link points to. Links checked on 2026-12-27.
#define SPOTIFY "https://open.spotify.com/track/"
static const char *const starterName[2] = { "/PALM/Backspin/classics.tsv", "/PALM/Backspin/newer.tsv" };
static const char *const starter[2] = {
  "#Classics (1975-1991)\n"
  "1975|Queen|Bohemian Rhapsody|" SPOTIFY "4u7EnebtmKWzUH433cf5Qv|A Night at the Opera\n"
  "1976|ABBA|Dancing Queen|" SPOTIFY "0GjEhVFGZW8afUYGChu3Rr|Arrival\n"
  "1982|Michael Jackson|Billie Jean|" SPOTIFY "5ChkMS8OtdzJeqyybCc9R5|Thriller (link: the 25th anniversary edition)\n"
  "1985|a-ha|Take on Me|" SPOTIFY "2WfaOiMkCvy7F5fcp2zZ8L|Hunting High and Low\n"
  "1987|Rick Astley|Never Gonna Give You Up|" SPOTIFY "4uLU6hMCjMI75M1A2tKUQC|Whenever You Need Somebody\n",
  "#Newer (1991-2019)\n"
  "1991|Nirvana|Smells Like Teen Spirit|" SPOTIFY "5ghIJDpPoe3CfHMGu71E6T|Nevermind\n"
  "2003|The White Stripes|Seven Nation Army|" SPOTIFY "3dPQuX8Gs42Y7b454ybpMR|Elephant\n"
  "2003|Britney Spears|Toxic|" SPOTIFY "6I9VzXrHxO9rA9A5euc8Ak|In the Zone\n"
  "2014|Mark Ronson, Bruno Mars|Uptown Funk|" SPOTIFY "32OlwWuMpZ6b0aN2RZOeMS|Uptown Special\n"
  "2019|The Weeknd|Blinding Lights|" SPOTIFY "0VjIjW4GlUZAMYd2vXMi3b|After Hours\n",
};
