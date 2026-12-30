#pragma once
#include "controls.hpp"

namespace desktop {
inline const string& scanArt(bool deep) {
    static const string drive = R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">
<defs>
 <linearGradient id="shell" x1="15%" y1="0%" x2="60%" y2="100%">
  <stop stop-color="#7CD8FF"/><stop offset=".54" stop-color="#4499FF"/><stop offset="1" stop-color="#2760ED"/>
 </linearGradient>
 <linearGradient id="face" x1="0%" y1="0%" x2="60%" y2="100%">
  <stop stop-color="#337AF4"/><stop offset="1" stop-color="#1B47C7"/>
 </linearGradient>
 <linearGradient id="bolt" x1="40%" y1="0%" x2="58%" y2="100%">
  <stop stop-color="#FFF677"/><stop offset=".46" stop-color="#FFD431"/><stop offset="1" stop-color="#FF951A"/>
 </linearGradient>
 <linearGradient id="scope" x1="18%" y1="0%" x2="69%" y2="100%">
  <stop stop-color="#49E5D2"/><stop offset=".52" stop-color="#13C4B6"/><stop offset="1" stop-color="#00948E"/>
 </linearGradient>
</defs>
<g stroke-linecap="round" stroke-linejoin="round">
 <rect x="5" y="42" width="46" height="11" rx="5.5" fill="#1B4DCA" opacity=".15"/>
 <path d="M2 36L9 15Q10.5 10 16 10H39Q44.5 10 46 15L53 36V42H2Z" fill="url(#shell)"/>
 <path d="M7 30L12 16Q13 13 16 13H31" fill="none" stroke="#BCEAFF" stroke-width="1.6"/>
 <path d="M16 20H25M14.5 25H20" stroke="#F5FCFF" stroke-width="2.6"/>
 <rect x="2" y="32" width="51" height="18" rx="6" fill="#193EAC"/>
 <rect x="2" y="31" width="51" height="17" rx="6" fill="url(#face)"/>
 <path d="M6 32Q7 31.5 9 31.5H31" fill="none" stroke="#84C4FF" stroke-width="1.5"/>
 <path d="M10 40H17" stroke="#E9F6FF" stroke-width="3.5"/>)svg";

    static const string quick = drive + R"svg(
 <path d="M49 8L23 37H37L32 59L60 28H45Z" fill="#D57912" stroke="#D57912" stroke-width="2"/>
 <path d="M49 6L23 35H37L32 57L60 26H45Z" fill="url(#bolt)" stroke="white" stroke-width="2.4"/>
 <path d="M26 33L47 10L43.9 25Z" fill="#FFF9AE" opacity=".57"/>
 <path d="M38 35L57 27.5L34.5 53Z" fill="#FF9E19" opacity=".53"/>
</g></svg>)svg";

    static const string detailed = drive + R"svg(
 <path d="M49 45L58 55" stroke="#007982" stroke-width="8.5"/>
 <path d="M49 43L58 53" stroke="url(#scope)" stroke-width="8.5"/>
 <circle cx="39" cy="34" r="17" fill="#037987"/>
 <circle cx="39" cy="32" r="17" fill="url(#scope)" stroke="white" stroke-width="2.2"/>
 <circle cx="39" cy="32" r="12" fill="#EEFFFC"/>
 <circle cx="39" cy="32" r="6.5" fill="none" stroke="#7FDCD2" stroke-width="1.5"/>
 <path d="M39 32V20Q45 20 48.7 25Z" fill="#43DAC3" opacity=".85"/>
 <path d="M39 32L48 25.5" stroke="#008D92" stroke-width="2.8"/>
 <circle cx="39" cy="32" r="2.7" fill="#008D92"/>
 <circle cx="33" cy="37" r="2" fill="#0CB8AC"/>
</g></svg>)svg";
    return deep ? detailed : quick;
}
} // namespace desktop
