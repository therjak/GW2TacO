module;

#include <string>
#include <string_view>
#include <vector>

export module whiteboard:css_item;

export namespace gui {

class CSS {
 public:
  CSS();
  virtual ~CSS();

  void SetID(std::string_view s);
  [[nodiscard]] std::string_view GetID() const;
  void AddClass(std::string_view s);
  void RemoveClass(std::string_view s);
  void ToggleClass(std::string_view s);
  bool HasClass(std::string_view s) const;
  [[nodiscard]] const std::vector<std::string>& GetClasses() const {
    return classes_;
  }
  bool IsFitForSelector(std::string_view selector) const;

  [[nodiscard]] virtual const std::string& GetType() const = 0;
  static const std::string& GetClassName() {
    static const std::string type = "IWBCSS";
    return type;
  }
  [[nodiscard]] virtual bool InstanceOf(std::string_view name) const = 0;
  virtual void CollectTypeNames(std::vector<std::string_view>& out) const {
    out.push_back(GetType());
  }

  virtual bool ApplyStyle(std::string_view prop, std::string_view value,
                          const std::vector<std::string>& Pseudo);
  std::string GetClassString();

 private:
  std::vector<std::string> classes_;
  std::string id_;
};

}  // namespace gui
