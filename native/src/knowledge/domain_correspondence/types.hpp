// Domain: domain-modeling
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::knowledge {

// Retain the file and optional line that support an individual link.
struct DomainCorrespondenceSource {
    std::string id;
    std::string file;
    std::optional<std::size_t> line;
};

// Show both implementation and spec witnesses for a relationship.
struct DomainCorrespondenceEvidence {
    std::vector<DomainCorrespondenceSource> code_symbols;
    std::vector<DomainCorrespondenceSource> spec_clauses;
};

// Weight a business link by the distinct symbols carrying it.
struct ProgramToBusinessCorrespondence {
    std::string business_domain_id;
    std::size_t weight = 0;
    DomainCorrespondenceEvidence evidence;
};

// Expose unowned symbols alongside the program domain's approved business links.
struct ProgramDomainCorrespondence {
    std::string program_domain_id;
    std::vector<ProgramToBusinessCorrespondence> business_domains;
    std::vector<DomainCorrespondenceSource> unlinked_code_symbols;
    std::size_t unlinked_code_symbol_count = 0;
};

// Trace a business domain back to the program domain implementing it.
struct BusinessToProgramCorrespondence {
    std::string program_domain_id;
    std::size_t weight = 0;
    DomainCorrespondenceEvidence evidence;
};

// Group the implementation links for an approved business domain.
struct BusinessDomainCorrespondence {
    std::string business_domain_id;
    std::vector<BusinessToProgramCorrespondence> program_domains;
};

// Show the implementing program domains for a single clause with code evidence.
struct SpecClauseProgramDomainCorrespondence {
    struct Evidence {
        std::vector<DomainCorrespondenceSource> code_symbols;
        DomainCorrespondenceSource spec_clause;
    };
    struct Program {
        std::string program_domain_id;
        std::size_t weight = 0;
        Evidence evidence;
    };
    std::string spec_clause_id;
    std::vector<Program> program_domains;
};

// Provide program, business and specification views of the same links.
struct DomainCorrespondenceQuery {
    std::vector<ProgramDomainCorrespondence> program_domains;
    std::vector<BusinessDomainCorrespondence> business_domains;
    std::vector<SpecClauseProgramDomainCorrespondence> spec_clauses;
};

} // namespace anatomia::knowledge
