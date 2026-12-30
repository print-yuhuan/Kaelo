#pragma once
#include "controls.hpp"

namespace desktop {
inline const string& illustration(const string& name) {
    static const auto drawings = [] {
        // Keep each assembled scene self-contained. NanoSVG resolves paint
        // servers but doesn't expand SVG symbols, filters or external assets.
        const string start = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="160" height="160" viewBox="0 0 160 160">
<defs>
 <linearGradient id="sheet" x1="20%" y1="5%" x2="75%" y2="100%">
  <stop stop-color="#FFFFFF"/><stop offset=".50" stop-color="#F3FAFF"/><stop offset="1" stop-color="#C2E3FF"/>
 </linearGradient>
 <linearGradient id="fold" x1="0%" y1="0%" x2="25%" y2="95%">
  <stop stop-color="#DAF4FF"/><stop offset="1" stop-color="#69ACFF"/>
 </linearGradient>
 <linearGradient id="azure" x1="12%" y1="0%" x2="72%" y2="100%">
  <stop stop-color="#77D5FF"/><stop offset=".48" stop-color="#378DFF"/><stop offset="1" stop-color="#2054DB"/>
 </linearGradient>
 <linearGradient id="edge" x1="0%" y1="0%" x2="86%" y2="90%">
  <stop stop-color="#4D9FFF"/><stop offset=".65" stop-color="#285EE0"/><stop offset="1" stop-color="#173CAB"/>
 </linearGradient>
 <linearGradient id="jade" x1="18%" y1="0%" x2="67%" y2="100%">
  <stop stop-color="#62E9E0"/><stop offset=".50" stop-color="#16CBBF"/><stop offset="1" stop-color="#0099A4"/>
 </linearGradient>
 <linearGradient id="glass" x1="5%" y1="0%" x2="77%" y2="97%">
  <stop stop-color="#BCE9FF"/><stop offset=".76" stop-color="#F8FEFF"/><stop offset="1" stop-color="#DAF5FF"/>
 </linearGradient>
 <linearGradient id="disc" x1="20%" y1="0%" x2="73%" y2="100%">
  <stop stop-color="#3385FF"/><stop offset=".34" stop-color="#73CEFF"/><stop offset=".62" stop-color="#64E3EA"/><stop offset="1" stop-color="#2766EA"/>
 </linearGradient>
 <linearGradient id="amber" x1="0%" y1="0%" x2="35%" y2="100%">
  <stop stop-color="#FFDF7D"/><stop offset=".57" stop-color="#FFB037"/><stop offset="1" stop-color="#F47E24"/>
 </linearGradient>
</defs>
<g stroke-linecap="round" stroke-linejoin="round">
 <ellipse cx="80" cy="119" rx="73" ry="19" fill="none" stroke="#D8E9FD" stroke-width="1.4"/>
 <ellipse cx="80" cy="119" rx="59" ry="14" fill="#EAF4FF"/>
 <ellipse cx="80" cy="119" rx="48" ry="10" fill="#ACCEFF" opacity=".43"/>
 <path d="M11 32h10m-5-5v10M134 46h12m-6-6v12M28 139h6m-3-3v6" stroke="#8BBEFF" stroke-width="2.5"/>
 <circle cx="124" cy="24" r="3.3" fill="#29C9BE"/>
 <circle cx="8" cy="79" r="2.4" fill="#62A6FF"/>
 <circle cx="151" cy="91" r="2.3" fill="#4BDBD3"/>)svg";

        const string folder = R"svg(
 <path d="M12 54Q11 45 21 44L41 41Q47 40 51 44L58 50L109 43Q117 42 119 51L125 103Q126 113 115 115L35 128Q24 129 22 119Z" fill="url(#edge)"/>
 <path d="M16 53Q15 49 21 48L41 45Q46 44 49 47L56 54L110 47Q115 46 116 52L121 99L27 114Z" fill="#548FFF"/>
 <path d="M30 54Q28 47 36 44L87 27L107 39L118 83L44 100Z" fill="url(#jade)"/>
 <path d="M42 40Q41 33 49 32L88 26L108 42L115 94L50 103Z" fill="#4784E8"/>
 <path d="M42 37Q41 30 49 29L87 23L107 39L114 90L50 99Z" fill="url(#sheet)" stroke="#A3CBFF" stroke-width="1.7"/>
 <path d="M87 23L89 36Q90 41 95 41L107 39Z" fill="url(#fold)"/>
 <path d="M55 45L76 42M56 54L94 48" fill="none" stroke="#81B4F7" stroke-width="4.3"/>
 <path d="M23 118L29 77Q30 69 39 68L124 57Q135 56 133 67L126 107Q125 115 116 116L35 128Q22 130 23 118Z" fill="url(#edge)"/>
 <path d="M24 115L30 74Q31 66 40 65L124 54Q135 53 133 64L126 104Q125 112 116 113L35 125Q23 127 24 115Z" fill="url(#azure)" stroke="#B9E9FF" stroke-width="1.5"/>
 <path d="M59 121L132 61L125 104Q124 111 116 112Z" fill="#1761E9" opacity=".37"/>
 <path d="M42 82L64 79" stroke="#E8F7FF" stroke-width="5.5"/>
 <path d="M41 91L53 89" stroke="#B9E3FF" stroke-width="3.5"/>)svg";

        // The lens and platter are centered on the local origin. Scale the
        // whole group so the rim and highlights stay in proportion.
        const string lens = R"svg(
 <path d="M19 20L34 35" stroke="#9BCAFF" stroke-width="11"/>
 <path d="M27 29L40 42" stroke="#1544B8" stroke-width="14"/>
 <path d="M28 27L41 40" stroke="url(#azure)" stroke-width="13"/>
 <circle cy="3" r="31" fill="#164BBF"/>
 <circle r="31" fill="url(#azure)" stroke="#E5F5FF" stroke-width="2"/>
 <circle r="24.5" fill="url(#glass)" stroke="#2375E6" stroke-width="2"/>
 <path d="M-17 -6Q-14 -15 -4 -17" stroke="white" stroke-width="4" fill="none"/>)svg";

        const string platter = R"svg(
 <circle cy="3" r="40" fill="#2361CF"/>
 <circle r="40" fill="url(#disc)" stroke="white" stroke-width="2.4"/>
 <path d="M0 0L-36 -14Q-31 -28 -16 -35Z M0 0L36 14Q30 28 16 35Z" fill="#EDFBFF" opacity=".72"/>
 <path d="M0 0L21 -32Q27 -28 31 -23Z M0 0L-21 32Q-27 28 -31 23Z" fill="#1664E9" opacity=".4"/>
 <g fill="none" stroke="#F2FCFF" stroke-width="1.2" opacity=".56">
  <circle r="34"/><circle r="30"/><circle r="19"/>
 </g>
 <circle r="13" fill="#357BCC"/>
 <circle cy="-1.5" r="11.5" fill="white"/>
 <circle cy="-1.5" r="6" fill="#85C2FF"/>)svg";

        std::map<string, string> scenes;
        scenes["empty"] = folder + R"svg(
 <g transform="translate(106 94)">)svg" + lens + "</g>";

        scenes["nothing"] = R"svg(
 <g transform="translate(15 40) skewY(-7)">
  <rect y="3" width="110" height="24" rx="7" fill="#8EBDFF"/>
  <rect y="36" width="110" height="24" rx="7" fill="#8EBDFF"/>
  <rect y="69" width="110" height="24" rx="7" fill="#8EBDFF"/>
  <g stroke="#ACD2FF" stroke-width="1.6" fill="url(#sheet)">
   <rect width="110" height="24" rx="7"/>
   <rect y="33" width="110" height="24" rx="7"/>
   <rect y="66" width="110" height="24" rx="7"/>
  </g>
  <rect x="8" y="6" width="12" height="12" rx="3" fill="url(#azure)"/>
  <rect x="8" y="39" width="12" height="12" rx="3" fill="url(#jade)"/>
  <rect x="8" y="72" width="12" height="12" rx="3" fill="url(#azure)"/>
  <path d="M30 12H65M30 45H83M30 78H56" stroke="#89B7F8" stroke-width="5"/>
 </g>
 <g transform="translate(101 85) scale(1.1)">)svg" + lens + R"svg(
  <path d="M-9 1H9" stroke="#3279E6" stroke-width="5.8"/>
 </g>)svg";

        scenes["history"] = R"svg(
 <g transform="translate(15 33) rotate(-8)">
  <rect x="2" y="4" width="91" height="105" rx="11" fill="url(#edge)"/>
  <rect width="91" height="104" rx="11" fill="url(#azure)"/>
  <rect x="8" y="10" width="76" height="87" rx="6" fill="#ACCFFF"/>
  <rect x="8" y="7" width="76" height="87" rx="6" fill="url(#sheet)" stroke="#D4ECFF" stroke-width="1.5"/>
  <path d="M22 -3V12M46 -3V12M70 -3V12" stroke="#1B5AD2" stroke-width="9"/>
  <path d="M21 -5V10M45 -5V10M69 -5V10" stroke="#6BDDDC" stroke-width="6"/>
  <path d="M21 28H50" stroke="#3986F7" stroke-width="6.5"/>
  <g fill="none" stroke="#8BB9F5" stroke-width="3">
   <rect x="19" y="42" width="9" height="9" rx="2"/>
   <rect x="19" y="61" width="9" height="9" rx="2"/>
  </g>
  <path d="M39 47H69M39 66H59M21 82H43" stroke="#BDD9F9" stroke-width="4"/>
 </g>
 <circle cx="113" cy="106" r="34" fill="#1950C7"/>
 <circle cx="113" cy="103" r="34" fill="url(#azure)" stroke="#F4FBFF" stroke-width="2"/>
 <circle cx="113" cy="103" r="27" fill="url(#sheet)"/>
 <path d="M90 103H93M113 123V126M133 103H136M113 80V83" stroke="#95C1F7" stroke-width="3"/>
 <path d="M113 88V103L125 110" fill="none" stroke="#2263D8" stroke-width="5.3"/>
 <circle cx="113" cy="103" r="4.8" fill="url(#jade)"/>)svg";

        scenes["error"] = R"svg(
 <path d="M11 92L133 77V96Q133 105 122 107L26 124Q11 126 11 114Z" fill="url(#edge)"/>
 <path d="M11 94L133 76V86Q133 94 123 96L25 112Q11 114 11 102Z" fill="#6BA9FF"/>
 <path d="M12 91L25 48Q27 41 36 39L105 28Q114 26 118 34L133 76Q136 87 124 89L25 106Q9 108 12 91Z" fill="url(#sheet)" stroke="#99C5FE" stroke-width="2"/>
 <path d="M24 115L43 112M51 111L58 110" stroke="#D9F6FF" stroke-width="4"/>
 <g transform="translate(71 65) rotate(-9) scale(.92 .61)">)svg" + platter + R"svg(</g>
 <path d="M107 80Q113 69 120 79L149 121Q156 133 144 135H89Q76 135 82 123Z" fill="#CA6220"/>
 <path d="M106 77Q113 66 120 76L149 118Q156 130 144 132H89Q76 132 82 120Z" fill="url(#amber)" stroke="white" stroke-width="2.6"/>
 <path d="M115 91V106" stroke="white" stroke-width="7"/>
 <circle cx="115" cy="119" r="4" fill="white"/>)svg";

        scenes["success"] = folder + R"svg(
 <circle cx="116" cy="108" r="33" fill="#067F99"/>
 <circle cx="116" cy="105" r="33" fill="url(#jade)" stroke="#EFFDFF" stroke-width="2.6"/>
 <path d="M89 105Q92 83 113 79" fill="none" stroke="#C5FFFC" stroke-width="2" opacity=".7"/>
 <path d="M101 106L111 116L132 94" stroke="#008D9B" stroke-width="8" fill="none"/>
 <path d="M101 104L111 114L132 92" stroke="white" stroke-width="7" fill="none"/>)svg";

        scenes["image"] = R"svg(
 <g transform="translate(19 30) rotate(-8)">
  <path d="M12 4H66L93 32V98Q93 110 81 110H12Q1 110 1 99V15Q1 4 12 4Z" fill="url(#edge)"/>
  <path d="M11 0H64L91 27V93Q91 104 80 104H11Q0 104 0 93V11Q0 0 11 0Z" fill="url(#sheet)" stroke="#8FBFFD" stroke-width="2"/>
  <path d="M64 0V20Q64 27 71 27H91L64 0Z" fill="url(#fold)"/>
  <path d="M65 23L88 43L91 27H71Q68 27 65 23Z" fill="#5A95EC" opacity=".15"/>
  <path d="M18 25H41" stroke="#307DFA" stroke-width="7"/>
  <path d="M18 43H69M18 55H57M18 67H37" stroke="#98C3F7" stroke-width="5"/>
  <path d="M18 86H30" stroke="#25C8B8" stroke-width="5"/>
 </g>
 <g transform="translate(104 95) scale(1.08)">)svg" + platter + "</g>";

        for (auto& scene : scenes) scene.second = start + scene.second + "</g></svg>";
        return scenes;
    }();
    return drawings.at(name);
}
} // namespace desktop
